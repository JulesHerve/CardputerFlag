#include "matcher.h"

#include <algorithm>

#include "fold_table.h"

namespace fh {

U32 utf8Decode(const std::string& text) {
  U32 out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size();) {
    unsigned char c = text[i];
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    char32_t cp = extra == 3 ? c & 0x07 : extra == 2 ? c & 0x0F : extra == 1 ? c & 0x1F : c;
    i++;
    for (int k = 0; k < extra && i < text.size(); k++, i++) cp = (cp << 6) | (text[i] & 0x3F);
    out.push_back(cp);
  }
  return out;
}

static void append(std::string& out, char32_t cp) {
  if (cp < 0x80) {
    out += char(cp);
  } else if (cp < 0x800) {
    out += char(0xC0 | (cp >> 6));
    out += char(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += char(0xE0 | (cp >> 12));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  } else {
    out += char(0xF0 | (cp >> 18));
    out += char(0x80 | ((cp >> 12) & 0x3F));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  }
}

std::string utf8Encode(const U32& text) {
  std::string out;
  for (char32_t cp : text) append(out, cp);
  return out;
}

size_t utf8Length(const std::string& text) {
  size_t n = 0;
  for (unsigned char c : text) n += (c & 0xC0) != 0x80;
  return n;
}

std::string fold(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (char32_t cp : utf8Decode(text)) {
    if (cp < 0x80) {
      out += char(cp >= 'A' && cp <= 'Z' ? cp + 32 : cp);
      continue;
    }
    const FoldEntry* end = kFold + sizeof(kFold) / sizeof(kFold[0]);
    const FoldEntry* found = std::lower_bound(kFold, end, cp, [](const FoldEntry& e, char32_t v) { return e.cp < v; });
    if (cp <= 0xFFFF && found != end && found->cp == cp) {
      const uint16_t* p = kFoldPool + found->at;
      for (int i = 1; i <= p[0]; i++) append(out, p[i]);
    } else {
      append(out, cp);
    }
  }
  return out;
}

static bool isCased(char32_t cp) {
  const CaseRange* end = kCased + sizeof(kCased) / sizeof(kCased[0]);
  const CaseRange* found = std::lower_bound(kCased, end, cp, [](const CaseRange& r, char32_t v) { return r.last < v; });
  return found != end && cp >= found->first;
}

static bool isWordCharacter(char32_t c) {
  if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  if (c <= 0xFFFF && isCased(c)) return true;
  // Scripts without case (Arabic, Hebrew, Indic, CJK, ...).
  return c >= 0x0590 && !((c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x303F) ||
                          (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF0F));
}

static std::string canonical(const std::string& word) {
  if (word == "saint" || word == "st" || word == "ste" || word == "sainte") return "st";
  if (word == "mount" || word == "mt") return "mt";
  return word;
}

static std::vector<std::string> words(const std::string& text) {
  std::vector<std::string> result;
  std::string word;
  for (char32_t c : utf8Decode(text)) {
    if (isWordCharacter(c)) {
      append(word, c);
    } else if (!word.empty()) {
      result.push_back(canonical(word));
      word.clear();
    }
  }
  if (!word.empty()) result.push_back(canonical(word));
  return result;
}

static std::string join(const std::vector<std::string>& parts) {
  std::string out;
  for (const auto& part : parts) {
    if (!out.empty()) out += ' ';
    out += part;
  }
  return out;
}

static std::string expandAmpersands(const std::string& text) {
  std::string out;
  for (char c : text) {
    if (c == '&') out += " and ";
    else out += c;
  }
  return out;
}

int tolerance(const std::string& target) {
  size_t length = utf8Length(target);
  if (length < 5) return 0;
  if (length < 10) return 1;
  return 2;
}

int levenshtein(const std::string& a, const std::string& b) {
  U32 x = utf8Decode(a), y = utf8Decode(b);
  if (x.empty()) return int(y.size());
  if (y.empty()) return int(x.size());
  std::vector<int> previous(y.size() + 1), current(y.size() + 1);
  for (size_t j = 0; j <= y.size(); j++) previous[j] = int(j);
  for (size_t i = 1; i <= x.size(); i++) {
    current[0] = int(i);
    for (size_t j = 1; j <= y.size(); j++) {
      int cost = x[i - 1] == y[j - 1] ? 0 : 1;
      current[j] = std::min({previous[j] + 1, current[j - 1] + 1, previous[j - 1] + cost});
    }
    previous.swap(current);
  }
  return previous[y.size()];
}

AnswerMatcher::AnswerMatcher(const std::vector<std::string>& ignoredWords) {
  for (const auto& word : ignoredWords) ignored_.push_back(fold(word));
}

std::string AnswerMatcher::normalize(const std::string& text) const {
  std::vector<std::string> all = words(expandAmpersands(fold(text)));
  std::vector<std::string> filtered;
  for (const auto& word : all) {
    if (word == "the" || word == "of") continue;
    if (std::find(ignored_.begin(), ignored_.end(), word) != ignored_.end()) continue;
    filtered.push_back(word);
  }
  return join(filtered.empty() ? all : filtered);
}

std::string AnswerMatcher::full(const std::string& text) const { return join(words(expandAmpersands(fold(text)))); }

Verdict AnswerMatcher::check(const std::string& input, const std::vector<std::string>& names,
                             const std::vector<std::string>& otherNames) const {
  std::string guess = normalize(input);
  if (guess.empty()) return {};
  bool acceptedExactly = std::any_of(names.begin(), names.end(), [&](const std::string& n) { return normalize(n) == guess; });
  if (!acceptedExactly &&
      std::any_of(otherNames.begin(), otherNames.end(), [&](const std::string& n) { return normalize(n) == guess; })) {
    return {};
  }
  bool close = false;
  for (const auto& name : names) {
    std::string target = normalize(name);
    if (guess == target) return {VerdictKind::Exact, ""};
    if (levenshtein(guess, target) <= tolerance(target)) close = true;
  }
  if (close) return {VerdictKind::Close, names[0]};
  return {};
}

}  // namespace fh

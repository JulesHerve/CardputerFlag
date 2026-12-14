// Port of flaggapp/src/lib/answerMatcher.ts: checks typed answers, forgiving case, accents,
// punctuation, articles and small typos.
#pragma once
#include <string>
#include <vector>

namespace fh {

using U32 = std::u32string;

U32 utf8Decode(const std::string& text);
std::string utf8Encode(const U32& text);
size_t utf8Length(const std::string& text);

/** Lower-case, without accents, with a few letters that don't decompose spelled out. */
std::string fold(const std::string& text);

int tolerance(const std::string& target);
int levenshtein(const std::string& a, const std::string& b);

enum class VerdictKind { Exact, Close, Wrong };
struct Verdict {
  VerdictKind kind = VerdictKind::Wrong;
  std::string spelling;  // the canonical spelling, when close
};

class AnswerMatcher {
 public:
  explicit AnswerMatcher(const std::vector<std::string>& ignoredWords = {});
  std::string normalize(const std::string& text) const;
  /** The whole name, folded, with nothing left out. */
  std::string full(const std::string& text) const;
  /** names: accepted names, canonical first. otherNames: names of other places. */
  Verdict check(const std::string& input, const std::vector<std::string>& names,
                const std::vector<std::string>& otherNames = {}) const;

 private:
  std::vector<std::string> ignored_;
};

}  // namespace fh

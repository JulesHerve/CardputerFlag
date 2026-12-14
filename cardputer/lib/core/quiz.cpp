#include "quiz.h"

#include <set>

#include "matcher.h"

namespace fh {

std::vector<int> pickRegions(const std::vector<QRegion>& regions, const std::vector<int>& pool,
                             const std::map<std::string, ReviewState>& states, int count, int64_t now, Random& random) {
  using Dated = std::pair<int, int64_t>;
  std::vector<Dated> due, later;
  std::vector<int> fresh;
  for (int i : pool) {
    auto state = states.find(regions[i].id);
    if (state == states.end() || state->second.lastReviewed < 0) fresh.push_back(i);
    else if (state->second.due <= now) due.push_back({i, state->second.due});
    else later.push_back({i, state->second.due});
  }
  auto byDue = [](const Dated& a, const Dated& b) { return a.second < b.second; };
  std::vector<int> ordered;
  due = shuffled(due, random);
  std::stable_sort(due.begin(), due.end(), byDue);
  for (auto& d : due) ordered.push_back(d.first);
  fresh = shuffled(fresh, random);
  std::stable_sort(fresh.begin(), fresh.end(), [&](int a, int b) { return regions[a].difficulty < regions[b].difficulty; });
  ordered.insert(ordered.end(), fresh.begin(), fresh.end());
  later = shuffled(later, random);
  std::stable_sort(later.begin(), later.end(), byDue);
  for (auto& d : later) ordered.push_back(d.first);
  size_t limit = count > 0 ? std::min(size_t(count), ordered.size()) : ordered.size();
  ordered.resize(limit);
  return shuffled(ordered, random);
}

std::vector<int> pickOptions(const std::vector<QRegion>& regions, int answer, const std::vector<int>& pool, int count,
                             Random& random) {
  std::vector<int> others;
  for (int i : pool)
    if (regions[i].id != regions[answer].id && regions[i].name != regions[answer].name) others.push_back(i);
  others = shuffled(others, random);
  std::vector<int> ordered, rest;
  for (int i : others)
    (std::abs(regions[i].difficulty - regions[answer].difficulty) <= 1 ? ordered : rest).push_back(i);
  ordered.insert(ordered.end(), rest.begin(), rest.end());
  std::vector<int> chosen;
  std::set<std::string> names{regions[answer].name};
  for (int i : ordered) {
    if (int(chosen.size()) >= count - 1) break;
    if (names.insert(regions[i].name).second) chosen.push_back(i);
  }
  chosen.push_back(answer);
  return shuffled(chosen, random);
}

Quiz::Quiz(std::vector<QRegion> regions, std::vector<std::string> ignoredWords, QuizConfig config,
           std::map<std::string, ReviewState> states, int64_t now, uint64_t seed)
    : regions_(std::move(regions)),
      ignored_(std::move(ignoredWords)),
      config_(std::move(config)),
      states_(std::move(states)),
      random_(seed) {
  for (int i = 0; i < int(regions_.size()); i++)
    if (regions_[i].quizzable) pool_.push_back(i);
  if (config_.isSprint) deadline = now + kSprintMs;
  makeQuestions(config_.isSprint ? 0 : config_.questionCount, now);
  // Only needed to choose the questions, and it's large. A sprint chooses again if it runs out, which
  // one with this many to get through can't in a minute.
  if (!config_.isSprint || pool_.size() > 90) std::map<std::string, ReviewState>().swap(states_);
  isFinished = questions.empty();
}

void Quiz::makeQuestions(int count, int64_t now) {
  std::vector<int> chosen;
  if (!config_.fixed.empty() && !config_.isSprint) {
    for (int i : config_.fixed)
      if (i >= 0 && i < int(regions_.size()) && regions_[i].quizzable) chosen.push_back(i);
  } else {
    chosen = pickRegions(regions_, pool_, states_, count, now, random_);
  }
  for (int i : chosen) addQuestion(i, false);
}

void Quiz::addQuestion(int answer, bool isRetry) {
  Question q;
  q.answer = answer;
  q.isRetry = isRetry;
  if (usesOptions(config_.mode)) q.options = pickOptions(regions_, answer, pool_, kOptionCount, random_);
  q.tileOrder = shuffled(std::vector<int>{0, 1, 2, 3, 4, 5}, random_);
  questions.push_back(std::move(q));
}

ReviewOut Quiz::record(Outcome result, Grade grade) {
  const Question question = questions[index];
  bool correct = result.correct();
  streak = correct ? streak + 1 : 0;
  outcome = std::move(result);
  log.push_back({question.answer, correct, question.isRetry});
  bestStreak = std::max(bestStreak, streak);
  if (!correct && config_.retryMistakes && !config_.isSprint && !question.isRetry) addQuestion(question.answer, true);
  // Only first attempts count towards spaced repetition.
  ReviewOut out;
  if (!question.isRetry) out = {question.answer, grade};
  return out;
}

ReviewOut Quiz::answerChoice(int choice) {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None) return {};
  bool correct = regions_[choice].id == regions_[q->answer].id;
  Outcome o;
  o.kind = correct ? OutcomeKind::Correct : OutcomeKind::Wrong;
  if (!correct) o.given = choice;
  return record(o, correct ? Grade::Good : Grade::Again);
}

ReviewOut Quiz::answerTapped(int region) {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None) return {};
  bool correct = region == q->answer;
  Outcome o;
  o.kind = correct ? OutcomeKind::Correct : OutcomeKind::Wrong;
  if (!correct) o.given = region;
  return record(o, correct ? Grade::Good : Grade::Again);
}

std::vector<std::string> Quiz::namesOf(int region) const {
  std::vector<std::string> names{regions_[region].name};
  names.insert(names.end(), regions_[region].aliases.begin(), regions_[region].aliases.end());
  return names;
}

std::vector<std::string> Quiz::otherNames(int answer) const {
  std::vector<std::string> names;
  for (int i = 0; i < int(regions_.size()); i++) {
    if (regions_[i].id == regions_[answer].id) continue;
    auto more = namesOf(i);
    names.insert(names.end(), more.begin(), more.end());
  }
  return names;
}

int Quiz::huntTilesShown() const {
  return outcome.kind != OutcomeKind::None ? kHuntTiles : std::min(kHuntTiles, int(guesses.size()) + 1);
}

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

ReviewOut Quiz::answerHunt(const std::string& text) {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None || trim(text).empty()) return {};
  AnswerMatcher matcher(ignored_);
  Verdict verdict = matcher.check(text, namesOf(q->answer), otherNames(q->answer));
  int shown = huntTilesShown();
  if (verdict.kind != VerdictKind::Wrong) {
    Outcome o;
    o.kind = verdict.kind == VerdictKind::Exact ? OutcomeKind::Correct : OutcomeKind::Close;
    o.spelling = verdict.spelling;
    return record(o, shown <= 2 ? Grade::Good : Grade::Hard);
  }
  guesses.push_back(trim(text));
  if (int(guesses.size()) < kHuntTiles) return {};
  Outcome o;
  o.kind = OutcomeKind::Wrong;
  std::string wanted = matcher.normalize(text);
  for (int i = 0; i < int(regions_.size()) && o.given < 0; i++)
    for (const auto& name : namesOf(i))
      if (matcher.normalize(name) == wanted) {
        o.given = i;
        break;
      }
  return record(o, Grade::Again);
}

std::vector<std::string> Quiz::huntSuggestions(const std::string& text, size_t limit) const {
  AnswerMatcher matcher;
  std::string needle = matcher.full(text);
  if (needle.empty()) return {};
  std::set<std::string> seen, used(guesses.begin(), guesses.end());
  std::vector<std::string> starts, contains;
  for (int i : pool_) {
    const std::string& name = regions_[i].name;
    if (!seen.insert(name).second) continue;
    size_t at = matcher.full(name).find(needle);
    if (at == std::string::npos) continue;
    (at == 0 ? starts : contains).push_back(name);
  }
  starts.insert(starts.end(), contains.begin(), contains.end());
  std::vector<std::string> out;
  for (const auto& name : starts) {
    if (out.size() >= limit) break;
    if (!used.count(name)) out.push_back(name);
  }
  return out;
}

ReviewOut Quiz::answerTyped(const std::string& text) {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None) return {};
  AnswerMatcher matcher(ignored_);
  Verdict verdict = matcher.check(text, namesOf(q->answer), otherNames(q->answer));
  Outcome o;
  switch (verdict.kind) {
    case VerdictKind::Exact:
      o.kind = OutcomeKind::Correct;
      return record(o, hintLevel > 0 ? Grade::Hard : Grade::Good);
    case VerdictKind::Close:
      o.kind = OutcomeKind::Close;
      o.spelling = verdict.spelling;
      return record(o, Grade::Hard);
    default:
      o.kind = OutcomeKind::Wrong;
      return record(o, Grade::Again);
  }
}

bool Quiz::isTypedAnswerExact(const std::string& text) const {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None || trim(text).empty()) return false;
  AnswerMatcher matcher(ignored_);
  std::string typed = matcher.full(text);
  if (utf8Length(typed) < 3) return false;
  for (const auto& name : namesOf(q->answer))
    if (matcher.full(name) == typed) return true;
  return false;
}

ReviewOut Quiz::giveUp() {
  if (!current() || outcome.kind != OutcomeKind::None) return {};
  Outcome o;
  o.kind = OutcomeKind::Wrong;
  return record(o, Grade::Again);
}

std::string Quiz::hint() {
  const Question* q = current();
  if (!q || outcome.kind != OutcomeKind::None) return "";
  U32 name = utf8Decode(regions_[q->answer].name);
  if (name.empty()) return "";
  hintLevel = std::min(hintLevel + 1, 2);
  std::string first = utf8Encode(U32(1, name[0]));
  if (hintLevel == 1) return "Starts with \xE2\x80\x9C" + first + "\xE2\x80\x9D";
  std::string out = first;
  for (size_t i = 1; i < name.size(); i++) {
    // A letter (anything that folds to a-z, or a non-ASCII letter) is hidden; spaces and marks show.
    std::string one = utf8Encode(U32(1, name[i]));
    std::string folded = fold(one);
    bool letter = (!folded.empty() && folded[0] >= 'a' && folded[0] <= 'z') || (name[i] >= 0x370 && name[i] < 0x2000);
    out += ' ';
    out += letter ? "_" : one;
  }
  return out;
}

void Quiz::advance(int64_t now) {
  if (outcome.kind == OutcomeKind::None) return;
  outcome = Outcome{};
  hintLevel = 0;
  guesses.clear();
  index++;
  if (config_.isSprint) {
    if (deadline >= 0 && now >= deadline) isFinished = true;
    else if (index >= int(questions.size())) makeQuestions(0, now);
  } else if (index >= int(questions.size())) {
    isFinished = true;
  }
}

void Quiz::tick(int64_t now) {
  if (deadline >= 0 && !isFinished && now >= deadline) isFinished = true;
}

int Quiz::correctCount() const {
  int n = 0;
  for (const auto& e : log) n += !e.isRetry && e.correct;
  return n;
}

int Quiz::answeredCount() const {
  int n = 0;
  for (const auto& e : log) n += !e.isRetry;
  return n;
}

std::vector<int> Quiz::mistakes() const {
  std::vector<int> out;
  std::set<std::string> seen;
  for (const auto& e : log)
    if (!e.isRetry && !e.correct && seen.insert(regions_[e.region].id).second) out.push_back(e.region);
  return out;
}

int Quiz::nichestCorrect() const {
  int best = -1;
  for (const auto& e : log) {
    if (e.isRetry || !e.correct || regions_[e.region].niche < 0) continue;
    if (best < 0 || regions_[e.region].niche > regions_[best].niche) best = e.region;
  }
  return best;
}

double Quiz::progress() const {
  if (questions.empty()) return 1;
  int done = index + (outcome.kind != OutcomeKind::None ? 1 : 0);
  return double(std::min(done, int(questions.size()))) / questions.size();
}

int64_t Quiz::timeRemaining(int64_t now) const { return deadline < 0 ? -1 : std::max<int64_t>(0, deadline - now); }

}  // namespace fh

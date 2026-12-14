// Port of flaggapp/src/lib/quiz.ts. Places are referred to by their index in `regions`.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "logic.h"

namespace fh {

enum class Mode { FlagToName, NameToFlag, TypeName, Hunt, FindOnMap };
inline bool usesOptions(Mode m) { return m == Mode::FlagToName || m == Mode::NameToFlag; }

constexpr int kHuntTiles = 6;
constexpr int kOptionCount = 4;
constexpr int64_t kSprintMs = 60000;

struct QRegion {
  std::string id;
  std::string name;
  std::vector<std::string> aliases;
  int difficulty = 2;
  bool quizzable = true;  // has a flag and isn't excluded
  double niche = -1;      // -1: none
};

struct QuizConfig {
  Mode mode = Mode::FlagToName;
  int questionCount = 10;  // 0: every region
  bool isSprint = false;
  bool retryMistakes = true;
  std::vector<int> fixed;  // ask exactly these, in this order (daily challenge)
  bool isDaily = false;
  bool isHard = false;
};

enum class OutcomeKind { None, Correct, Close, Wrong };
struct Outcome {
  OutcomeKind kind = OutcomeKind::None;
  std::string spelling;
  int given = -1;  // the option or map place picked, if wrong
  bool correct() const { return kind == OutcomeKind::Correct || kind == OutcomeKind::Close; }
};

/** A few small numbers held in place: a sprint has hundreds of questions, and memory is short. */
template <int N>
class Few {
 public:
  Few() = default;
  Few& operator=(const std::vector<int>& from) {
    count_ = 0;
    for (int value : from)
      if (count_ < N) items_[count_++] = int16_t(value);
    return *this;
  }
  size_t size() const { return count_; }
  bool empty() const { return !count_; }
  bool operator==(const std::vector<int>& other) const { return std::vector<int>(begin(), end()) == other; }
  int operator[](size_t i) const { return items_[i]; }
  int16_t* begin() { return items_; }
  int16_t* end() { return items_ + count_; }
  const int16_t* begin() const { return items_; }
  const int16_t* end() const { return items_ + count_; }
  operator std::vector<int>() const { return std::vector<int>(begin(), end()); }

 private:
  int16_t items_[N] = {};
  uint8_t count_ = 0;
};

struct Question {
  int answer;
  Few<4> options;
  bool isRetry;
  Few<6> tileOrder;
};

struct LogEntry {
  int region;
  bool correct;
  bool isRetry;
};

/** A spaced-repetition review to store after an answer; region -1 means none. */
struct ReviewOut {
  int region = -1;
  Grade grade = Grade::Again;
};

/** Due first (most overdue first), then new (easiest first), then upcoming reviews. */
std::vector<int> pickRegions(const std::vector<QRegion>& regions, const std::vector<int>& pool,
                             const std::map<std::string, ReviewState>& states, int count, int64_t now, Random& random);

std::vector<int> pickOptions(const std::vector<QRegion>& regions, int answer, const std::vector<int>& pool, int count,
                             Random& random);

class Quiz {
 public:
  Quiz(std::vector<QRegion> regions, std::vector<std::string> ignoredWords, QuizConfig config,
       std::map<std::string, ReviewState> states, int64_t now, uint64_t seed);

  const std::vector<QRegion>& regions() const { return regions_; }
  const QuizConfig& config() const { return config_; }
  const Question* current() const { return index < int(questions.size()) ? &questions[index] : nullptr; }

  ReviewOut answerChoice(int choice);
  /** A tap on the map; -1 for nowhere. */
  ReviewOut answerTapped(int region);
  ReviewOut answerHunt(const std::string& text);
  ReviewOut answerTyped(const std::string& text);
  ReviewOut giveUp();
  /** Returns the hint to show, or "" when there's none. */
  std::string hint();
  bool isTypedAnswerExact(const std::string& text) const;
  std::vector<std::string> huntSuggestions(const std::string& text, size_t limit = 5) const;
  int huntTilesShown() const;

  void advance(int64_t now);
  void tick(int64_t now);
  void finish() { isFinished = true; }

  int correctCount() const;
  int answeredCount() const;
  std::vector<int> mistakes() const;
  int nichestCorrect() const;  // region index or -1
  double progress() const;
  int64_t timeRemaining(int64_t now) const;

  std::vector<Question> questions;
  std::vector<LogEntry> log;
  std::vector<std::string> guesses;  // Flag Hunt: wrong guesses for the current question
  int index = 0;
  Outcome outcome;
  int streak = 0;
  int bestStreak = 0;
  int hintLevel = 0;
  bool isFinished = false;
  int64_t deadline = -1;

 private:
  void makeQuestions(int count, int64_t now);
  void addQuestion(int answer, bool isRetry);
  ReviewOut record(Outcome outcome, Grade grade);
  std::vector<std::string> namesOf(int region) const;
  std::vector<std::string> otherNames(int answer) const;

  std::vector<QRegion> regions_;
  std::vector<std::string> ignored_;
  QuizConfig config_;
  std::map<std::string, ReviewState> states_;
  std::vector<int> pool_;  // quizzable places
  Random random_;
};

}  // namespace fh

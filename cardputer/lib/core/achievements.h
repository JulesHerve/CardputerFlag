// Port of flaggapp/src/lib/achievements.ts.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "logic.h"

namespace fh {

struct AchievementStats {
  int flagsStudied = 0, flagsMastered = 0, quizzesPlayed = 0, perfectRounds = 0, dailyChallenges = 0, longestStreak = 0,
      bestSprint = 0, favourites = 0, packsPlayed = 0, packsCompleted = 0, bestTypingStreak = 0, bestMapStreak = 0,
      studySessions = 0, deepCuts = 0, shelfCount = 0, singularOnShelf = 0, packsOnShelf = 0;
  int knownByLevel[kNicheLevels + 1] = {};
};

struct Achievement {
  const char* id;
  const char* title;
  const char* detail;
  int goal;
  int (*value)(const AchievementStats&);
};

#define FH_STAT(expression) [](const AchievementStats& s) -> int { return expression; }
inline const std::vector<Achievement>& achievements() {
  static const std::vector<Achievement> list = {
      {"first-quiz", "First Flag", "Finish your first quiz", 1, FH_STAT(s.quizzesPlayed)},
      {"perfect-round", "Flawless", "Finish a round of 10 or more without a mistake", 1, FH_STAT(s.perfectRounds)},
      {"perfect-10", "Perfectionist", "Finish 10 flawless rounds", 10, FH_STAT(s.perfectRounds)},
      {"streak-3", "Warming Up", "Practise 3 days in a row", 3, FH_STAT(s.longestStreak)},
      {"streak-7", "On Fire", "Practise 7 days in a row", 7, FH_STAT(s.longestStreak)},
      {"streak-30", "Unstoppable", "Practise 30 days in a row", 30, FH_STAT(s.longestStreak)},
      {"streak-100", "Legend", "Practise 100 days in a row", 100, FH_STAT(s.longestStreak)},
      {"daily-1", "Daily Dose", "Finish a daily challenge", 1, FH_STAT(s.dailyChallenges)},
      {"daily-30", "Regular", "Finish 30 daily challenges", 30, FH_STAT(s.dailyChallenges)},
      {"studied-50", "Explorer", "Study 50 different flags", 50, FH_STAT(s.flagsStudied)},
      {"studied-500", "Globetrotter", "Study 500 different flags", 500, FH_STAT(s.flagsStudied)},
      {"studied-2000", "Vexillologist", "Study 2,000 different flags", 2000, FH_STAT(s.flagsStudied)},
      {"mastered-25", "Sharp Eye", "Master 25 flags", 25, FH_STAT(s.flagsMastered)},
      {"mastered-195", "World Class", "Master 195 flags", 195, FH_STAT(s.flagsMastered)},
      {"mastered-1000", "Flag Sage", "Master 1,000 flags", 1000, FH_STAT(s.flagsMastered)},
      {"pack-complete", "Pack Complete", "Know every flag in a pack", 1, FH_STAT(s.packsCompleted)},
      {"packs-complete-10", "Completionist", "Know every flag in 10 packs", 10, FH_STAT(s.packsCompleted)},
      {"packs-10", "Wanderer", "Play 10 different packs", 10, FH_STAT(s.packsPlayed)},
      {"sprint-20", "Speed Demon", "Get 20 right in one 60-second sprint", 20, FH_STAT(s.bestSprint)},
      {"typing-10", "Speller", "Type 10 names right in a row", 10, FH_STAT(s.bestTypingStreak)},
      {"map-10", "Cartographer", "Find 10 flags on the map in a row", 10, FH_STAT(s.bestMapStreak)},
      {"favourites-10", "Collector", "Add 10 flags to your favourites", 10, FH_STAT(s.shelfCount)},
      {"study-10", "Bookworm", "Finish 10 flashcard sessions", 10, FH_STAT(s.studySessions)},
      {"niche-2", "Off the Map", "Know 10 Regional flags", kNicheThreshold, FH_STAT(s.knownByLevel[2])},
      {"niche-3", "Niche Explorer", "Know 10 Niche flags", kNicheThreshold, FH_STAT(s.knownByLevel[3])},
      {"niche-4", "Deep Diver", "Know 10 Deep cut flags", kNicheThreshold, FH_STAT(s.knownByLevel[4])},
      {"niche-5", "Singular Mind", "Know 10 Singular flags", kNicheThreshold, FH_STAT(s.knownByLevel[5])},
      {"deep-cut", "Rarest of the Rare", "Know one of the 100 most niche flags in the app", 1, FH_STAT(s.deepCuts)},
      {"shelf-1", "First Find", "Add your first favourite flag", 1, FH_STAT(s.shelfCount)},
      {"shelf-100", "Flag Hoarder", "Add 100 flags to your favourites", 100, FH_STAT(s.shelfCount)},
      {"shelf-singular", "Singular Find", "Add a Singular flag to your favourites", 1, FH_STAT(s.singularOnShelf)},
      {"shelf-pack", "Gotta Flag \xE2\x80\x99" "Em All", "Add every flag in a pack to your favourites", 1,
       FH_STAT(s.packsOnShelf)},
      {"niche-50", "Hipster", "Know 50 Singular flags", 50, FH_STAT(s.knownByLevel[5])},
  };
  return list;
}
#undef FH_STAT

struct AchievementGroup {
  const char* id;
  const char* title;
  uint32_t color;
  std::vector<const char*> ids;
};

inline const std::vector<AchievementGroup>& achievementGroups() {
  static const std::vector<AchievementGroup> groups = {
      {"quiz", "Quiz skills", 0x615D59, {"first-quiz", "perfect-round", "perfect-10", "sprint-20", "typing-10", "map-10"}},
      {"streaks", "Streaks & daily", 0xFFD21E, {"streak-3", "streak-7", "streak-30", "streak-100", "daily-1", "daily-30"}},
      {"learning", "Learning", 0x141312, {"studied-50", "studied-500", "studied-2000", "mastered-25", "mastered-195", "mastered-1000", "study-10"}},
      {"packs", "Packs", 0x615D59, {"pack-complete", "packs-complete-10", "packs-10"}},
      {"niche", "Niche", 0xFFD21E, {"niche-2", "niche-3", "niche-4", "niche-5", "niche-50", "deep-cut"}},
      {"shelf", "Favourites", 0x141312, {"shelf-1", "favourites-10", "shelf-100", "shelf-singular", "shelf-pack"}},
  };
  return groups;
}

/** One stored review, with what the app's niche index says about the flag. */
struct StatReview {
  std::string pack;
  std::string key;       // "packID/regionID"
  std::string identity;  // one per flag, whichever pack it's in
  Mastery mastery;
  double score = 0;
  int rank = 0;  // 0: not ranked
};

struct StatResult {
  std::string pack;
  int mode;  // Mode, or -1 for a flashcard session
  int correct, total, bestStreak, day;
  bool isDaily, isSprint;
};

struct ShelfStats {
  int shelfCount = 0, singularOnShelf = 0, packsOnShelf = 0;
};

/**
 * Adds up the stats one review and result at a time, so the device never holds every
 * record in memory at once.
 */
class StatsBuilder {
 public:
  explicit StatsBuilder(int rankedTotal) : ranked_(rankedTotal) {}

  /** `identity` numbers the flag itself, so one flag in two packs counts once. */
  void review(const std::string& pack, int identity, Mastery mastery, double score, int rank) {
    if (mastery >= Mastery::Familiar) familiarByPack_[pack]++;
    if (identity >= 0) {
      if (identity >= int(seen_.size())) seen_.resize(identity + 1, false);
      if (seen_[identity]) return;
      seen_[identity] = true;
    }
    if (mastery != Mastery::New) stats_.flagsStudied++;
    if (mastery == Mastery::Mastered) stats_.flagsMastered++;
    if (mastery >= Mastery::Familiar && rank > 0) {
      stats_.knownByLevel[levelForScore(score)]++;
      if (rank > ranked_ - kDeepCutCount) stats_.deepCuts++;
    }
  }

  void result(const StatResult& r) {
    days_.insert(r.day);
    if (r.pack != "daily") played_.insert(r.pack);
    if (r.mode < 0) {
      stats_.studySessions++;
      return;
    }
    stats_.quizzesPlayed++;
    if (!r.isSprint && r.total >= 10 && r.correct == r.total) stats_.perfectRounds++;
    if (r.isDaily) stats_.dailyChallenges++;
    if (r.isSprint) stats_.bestSprint = std::max(stats_.bestSprint, r.correct);
    if (r.mode == 2) stats_.bestTypingStreak = std::max(stats_.bestTypingStreak, r.bestStreak);
    if (r.mode == 4) stats_.bestMapStreak = std::max(stats_.bestMapStreak, r.bestStreak);
  }

  AchievementStats finish(int favourites, const std::map<std::string, int>& packSizes, const ShelfStats& shelf,
                          int today) {
    for (const auto& entry : familiarByPack_) {
      auto size = packSizes.find(entry.first);
      if (size != packSizes.end() && size->second > 0 && entry.second >= size->second) stats_.packsCompleted++;
    }
    stats_.packsPlayed = int(played_.size());
    stats_.longestStreak = streakSummary(days_, today).longest;
    stats_.favourites = favourites;
    stats_.shelfCount = shelf.shelfCount;
    stats_.singularOnShelf = shelf.singularOnShelf;
    stats_.packsOnShelf = shelf.packsOnShelf;
    return stats_;
  }

 private:
  int ranked_;
  AchievementStats stats_;
  std::map<std::string, int> familiarByPack_;
  std::vector<bool> seen_;
  std::set<int> days_;
  std::set<std::string> played_;
};

}  // namespace fh

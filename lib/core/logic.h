// Ports of flaggapp/src/lib: random.ts, srs.ts, niche.ts, and the date, streak and depth
// parts of daily.ts. Pure C++, so the same code is tested on the computer.
#pragma once
#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fh {

/** JavaScript's Math.round: halves go up. */
inline double jsRound(double x) { return std::floor(x + 0.5); }

// ---- random.ts ----

/** SplitMix64, so the device picks the same daily challenge as the phone. */
class Random {
 public:
  explicit Random(uint64_t seed) : state_(seed) {}
  double next() {
    state_ += 0x9E3779B97F4A7C15ULL;
    uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return double(z >> 11) / 9007199254740992.0;
  }

 private:
  uint64_t state_;
};

inline uint64_t daySeed(int day, uint64_t salt) { return uint64_t(int64_t(day)) * salt; }

/** Fisher-Yates, in the same order as shuffled() in the app. */
template <class T>
std::vector<T> shuffled(std::vector<T> items, Random& random) {
  for (int i = int(items.size()) - 1; i > 0; i--) {
    int j = int(std::floor(random.next() * (i + 1)));
    std::swap(items[i], items[j]);
  }
  return items;
}

// ---- dates ----

/** Days from 1970-01-01 for a calendar date (Howard Hinnant's civil-days algorithm). */
inline int daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = unsigned(y - era * 400);
  unsigned doy = (153u * unsigned(m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(d) - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + int(doe) - 719468;
}

inline void civilFromDays(int z, int& y, int& m, int& d) {
  z += 719468;
  int era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = unsigned(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = int(yoe) + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  d = int(doy - (153 * mp + 2) / 5 + 1);
  m = int(mp < 10 ? mp + 3 : mp - 9);
  y += m <= 2;
}

/** The app's dayNumber: days since 1 January 2001, for a local calendar date. */
inline int dayNumber(int year, int month, int day) { return daysFromCivil(year, month, day) - daysFromCivil(2001, 1, 1); }

/** 0 = Sunday, for a day number. 1 January 2001 was a Monday. */
inline int weekday(int dayNo) { return (((dayNo + 1) % 7) + 7) % 7; }

// ---- srs.ts ----

enum class Grade : int { Again = 1, Hard = 3, Good = 4, Easy = 5 };
inline bool isCorrectGrade(Grade g) { return g != Grade::Again; }

constexpr double kInitialEase = 2.5;
constexpr double kMinimumEase = 1.3;
constexpr int64_t kRelearnDelayMs = 10 * 60 * 1000;
constexpr int64_t kDayMs = 86400000;

struct ReviewState {
  double ease = kInitialEase;
  int32_t intervalDays = 0;
  int32_t repetitions = 0;
  int32_t lapses = 0;
  int64_t due = 0;
  int64_t lastReviewed = -1;  // -1: never
  bool typed = false;
};

inline ReviewState initialReviewState(int64_t now) {
  ReviewState s;
  s.due = now;
  return s;
}

inline ReviewState review(const ReviewState& state, Grade grade, int64_t now, bool typed = false) {
  ReviewState next = state;
  next.lastReviewed = now;
  if (isCorrectGrade(grade)) {
    if (typed) next.typed = true;
    if (next.repetitions == 0) next.intervalDays = 1;
    else if (next.repetitions == 1) next.intervalDays = grade == Grade::Easy ? 4 : 3;
    else next.intervalDays = int32_t(std::min(jsRound(next.intervalDays * next.ease), 1.0e9));
    if (grade == Grade::Hard) next.intervalDays = int32_t(std::max(1.0, jsRound(next.intervalDays * 0.6)));
    next.repetitions += 1;
    next.due = now + int64_t(next.intervalDays) * kDayMs;
  } else {
    next.repetitions = 0;
    next.lapses += 1;
    next.typed = false;
    next.intervalDays = 0;
    next.due = now + kRelearnDelayMs;
  }
  int quality = int(grade);
  double delta = 0.1 - (5 - quality) * (0.08 + (5 - quality) * 0.02);
  next.ease = std::max(kMinimumEase, next.ease + delta);
  return next;
}

enum class Mastery : int { New = 0, Learning = 1, Familiar = 2, Mastered = 3 };

inline Mastery masteryOf(const ReviewState& s) {
  if (s.lastReviewed < 0) return Mastery::New;
  if (s.intervalDays >= 21) return s.typed ? Mastery::Mastered : Mastery::Familiar;
  if (s.intervalDays >= 3) return Mastery::Familiar;
  return Mastery::Learning;
}

inline const char* masteryTitle(Mastery m) {
  static const char* const titles[] = {"New", "Learning", "Familiar", "Mastered"};
  return titles[int(m)];
}

// ---- niche.ts ----

constexpr int kNicheLevels = 5;
constexpr int kNicheThreshold = 10;
constexpr int kDeepCutCount = 100;

/** 1 (Known) to 5 (Singular). */
inline int levelForScore(double score) {
  for (int level = kNicheLevels; level > 1; level--)
    if (score >= (level - 1) * 20) return level;
  return 1;
}
inline int levelFloor(int level) { return (level - 1) * 20; }

inline const char* levelTitle(int level) {
  static const char* const titles[] = {"Known", "Regional", "Niche", "Deep cut", "Singular"};
  return titles[std::max(1, std::min(5, level)) - 1];
}

/** "More niche than N%": share of ranked flags less niche than this one. */
inline int percentileOfRank(int rank, int total) {
  if (rank <= 0 || total <= 0) return 0;
  return int(std::min(99.0, std::max(1.0, jsRound(double(rank) / total * 100))));
}

inline std::string formatCount(int n) {
  std::string s = std::to_string(n);
  for (int i = int(s.size()) - 3; i > (n < 0 ? 1 : 0); i -= 3) s.insert(i, ",");
  return s;
}

// ---- daily.ts: streaks and depth ----

struct Streak {
  int current = 0;
  int longest = 0;
  bool practisedToday = false;
};

/** `days` are the day numbers with at least one finished session. */
inline Streak streakSummary(const std::set<int>& days, int today) {
  Streak s;
  s.practisedToday = days.count(today) > 0;
  for (int day = s.practisedToday ? today : today - 1; days.count(day); day--) s.current++;
  for (int start : days) {
    if (days.count(start - 1)) continue;
    int length = 1;
    while (days.count(start + length)) length++;
    s.longest = std::max(s.longest, length);
  }
  return s;
}

constexpr int kDailyStartDepth = 15;
constexpr int kDailySensitivity = 15;
constexpr int kDailyDistractors = 30;
constexpr int kDailyHardOffset = 20;

struct DailyResult {
  int day;
  int correct;
  int total;
  bool isDaily;
  bool isHard;
};

/** Your daily depth on a given day, from the daily challenges played before it. */
inline int dailyDepth(const std::vector<DailyResult>& results, int today) {
  std::map<int, std::pair<int, int>> byDay;
  for (const auto& r : results)
    if (r.isDaily && !r.isHard && r.total > 0 && r.day < today && !byDay.count(r.day)) byDay[r.day] = {r.correct, r.total};
  double depth = kDailyStartDepth;
  for (const auto& entry : byDay) {
    depth += (double(entry.second.first) / entry.second.second - 0.7) * kDailySensitivity;
    depth = std::max(5.0, std::min(95.0, depth));
  }
  return int(jsRound(depth));
}

inline int hardDepth(int depth) { return std::min(95, depth + kDailyHardOffset); }

/** A flag in the daily pool (pool.bin: already sorted, one per name). */
// Small on purpose: the Cardputer holds one per flag while it picks the daily challenge.
struct PoolFlag {
  int16_t flag;
  int16_t score10;  // depth x 10
  int16_t pack;
};

struct DailyPick {
  std::vector<int> asked;  // indexes into the pool
  std::vector<int> others;
};

/** AdaptiveDaily.pick: three flags just below the depth, four at it, three beyond. */
inline DailyPick dailyPick(const std::vector<PoolFlag>& flags, int depth, int today) {
  Random random(daySeed(today, 0x2545F4914F6CDD1DULL + uint64_t(depth)));
  auto band = [&](int low, int high, int widen) {
    std::vector<int> out;
    for (size_t i = 0; i < flags.size(); i++) {
      int s = flags[i].score10;
      if (s >= (low - widen) * 10 && s < (high + widen) * 10) out.push_back(int(i));
    }
    return out;
  };
  DailyPick pick;
  std::map<int, int> perPack;
  auto taken = [&](int i) { return std::find(pick.asked.begin(), pick.asked.end(), i) != pick.asked.end(); };
  auto take = [&](const std::vector<int>& candidates, int count) {
    for (int i : shuffled(candidates, random)) {
      if (count == 0) break;
      if (taken(i) || perPack[flags[i].pack] >= 2) continue;
      pick.asked.push_back(i);
      perPack[flags[i].pack]++;
      count--;
    }
    return count;
  };
  const int plan[3][3] = {{depth - 14, depth - 4, 3}, {depth - 4, depth + 4, 4}, {depth + 4, depth + 14, 3}};
  for (const auto& p : plan) {
    int left = p[2];
    for (int widen = 0; left > 0 && widen <= 40; widen += 5) left = take(band(p[0], p[1], widen), left);
  }
  std::vector<int> rest;
  for (int i : band(depth - 15, depth + 15, 0))
    if (!taken(i)) rest.push_back(i);
  rest = shuffled(rest, random);
  if (int(rest.size()) > kDailyDistractors) rest.resize(kDailyDistractors);
  pick.others = rest;
  pick.asked = shuffled(pick.asked, random);
  return pick;
}

// ---- niches.ts ----

struct Niche {
  const char* id;
  const char* title;
};
inline const std::vector<Niche>& niches() {
  static const std::vector<Niche> list = {
      {"towns", "Cities & towns"}, {"counties", "Counties & shires"}, {"islands", "Islands"},
      {"states", "States & provinces"}, {"countries", "Countries"}, {"lost", "Lost countries"},
      {"micronations", "Micronations"}, {"signals", "Signal flags"}, {"royals", "Royal & presidential standards"},
      {"organisations", "Organisations & militaries"}, {"pirates", "Pirate flags"},
      {"peoples", "Peoples & disputed lands"}, {"antarctic", "Antarctic flags"}};
  return list;
}
inline std::vector<std::string> defaultNiches() { return {"towns", "islands", "states"}; }

/** The niches a pack belongs to. `tag` is the pack's place tag ("COUNTRY", "TOWN", ...). */
inline std::vector<std::string> packNiches(const std::string& id, const std::string& section, const std::string& tag) {
  static const std::map<std::string, std::string> special = {
      {"micronations", "micronations"}, {"maritime", "signals"}, {"royal-standards", "royals"},
      {"presidential-standards", "royals"}, {"former-presidential-standards", "royals"},
      {"international-bodies", "organisations"}, {"naval-ensigns", "organisations"},
      {"military-flags", "organisations"}, {"pirate-flags", "pirates"}, {"peoples", "peoples"},
      {"disputed-territories", "peoples"}, {"breakaway-regions", "peoples"}, {"antarctic", "antarctic"}};
  static const std::set<std::string> islandPacks = {"territories", "wf-kingdoms", "channel-islands"};
  static const std::set<std::string> islandCountries = {"km-islands", "fm-states", "pw-states", "sb-provinces",
                                                        "vu-provinces", "cv-municipalities", "mt-local-councils",
                                                        "tt-regions-boroughs"};
  auto found = special.find(id);
  if (found != special.end()) return {found->second};
  std::vector<std::string> out;
  if (islandPacks.count(id)) out.push_back("islands");
  if (section == "historical") {
    out.push_back("lost");
    return out;
  }
  if (islandCountries.count(id)) return {"states"};
  if (tag == "COUNTRY" || tag == "NATION") out.push_back("countries");
  else if (tag == "TOWN") out.push_back("towns");
  else if (tag == "COUNTY") out.push_back("counties");
  else if (tag == "TERRITORY" || tag == "ISLAND") {
    if (out.empty()) out.push_back("islands");
  } else {
    out.push_back("states");
  }
  return out;
}

/** Today's picks from the player's niches, from candidates in directory order. */
inline std::vector<int> nicheFeed(const std::vector<int>& candidates, int today, size_t count = 8) {
  Random random(daySeed(today, 0x6E1C4EULL));
  std::vector<int> picked = shuffled(candidates, random);
  if (picked.size() > count) picked.resize(count);
  return picked;
}

}  // namespace fh

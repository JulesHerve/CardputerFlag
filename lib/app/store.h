// Progress and settings, kept as small text files on flash. Places are stored by pack and
// region ID, so they survive a newer export of the card.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "platform.h"
#include "sdformat.h"

namespace fh {

struct Settings {
  bool dark = false;
  bool sound = false;  // silent unless switched on
  bool keyHints = true;  // the bar along the bottom that lists the keys
  int brightness = 140;
  int idleMinutes = 2;
  std::string timeZone = "GMT0BST,M3.5.0/1,M10.5.0";  // UK
  std::vector<std::string> niches;
  bool nichesChosen = false;
  int accent = 0;  // which of the accent colours marks the selection
  bool largeText = false;
  bool idleFullFlag = true;  // the idle screen: a full-screen flag, or the flag beside a big clock
  int idleFlagMinutes = 3;  // how often the idle screen changes flag; 0 never
  bool smallScreen = true;  // the Cardputer's own screen shows score, battery and keys
};

struct Record {
  ReviewState state;
  int correct = 0, incorrect = 0;
  int64_t learnedAt = -1;
  int flag = -1, score10 = 0, rank = 0;
};
using Records = std::map<std::string, Record>;  // by region ID, for one pack

struct Favourite {
  std::string pack, region;
  int64_t createdAt = 0;
  int flag = -1, score10 = 0;
};

struct Session {
  std::string pack;  // or "daily"
  int mode = 0;      // Mode, or -1 for flashcards
  int correct = 0, total = 0, bestStreak = 0;
  int64_t date = 0;
  int day = 0;
  bool isDaily = false, isHard = false, isSprint = false;
};

class Store {
 public:
  Store(Platform& platform, SdData& sd) : platform_(platform), sd_(sd) {}
  void load();

  Settings settings;
  void saveSettings();

  /** All of a pack's progress: tens of KB for a big pack, so don't hold it longer than needed. */
  Records records(const std::string& pack) const;
  /** One place's progress, without loading the rest. False if it has none. */
  bool record(const std::string& pack, const std::string& region, Record& out) const;
  std::map<std::string, ReviewState> states(const std::string& pack) const;
  /** Records one answer, for this place and for others that share its flag. */
  void recordReview(int pack, const Region& region, Grade grade, bool typed);
  void resetPack(const std::string& pack);
  /** How many of a pack's places are at least Familiar. */
  int familiar(const std::string& pack) const;

  std::vector<Favourite> favourites;  // oldest first
  bool isFavourite(const std::string& pack, const std::string& region) const;
  bool isFavouriteFlag(int flag) const;
  /** Returns true if the place is now a favourite. */
  bool toggleFavourite(int pack, const Region& region);

  std::vector<Session> sessions;
  void addSession(Session session);
  std::set<int> practiceDays() const;
  Streak streak(int today) const { return streakSummary(practiceDays(), today); }

  /** Calls fn for every stored review. */
  template <class Fn>
  void eachRecord(Fn fn) const {
    // One small file at a time: a whole big pack's progress is a lot of memory.
    for (const auto& pack : packsWithRecords_)
      for (int shard = 0; shard < kShards; shard++)
        for (const auto& entry : shardRecords(pack, shard)) fn(pack, entry.first, entry.second);
  }

 private:
  static constexpr int kShards = 4;
  Records shardRecords(const std::string& pack, int shard) const;
  void saveFavourites();
  void saveSummary();
  void applyReview(const std::string& pack, const Region& region, Grade grade, bool typed);

  Platform& platform_;
  SdData& sd_;
  std::map<std::string, int> summary_;  // pack -> familiar count
  std::vector<std::string> packsWithRecords_;
};

}  // namespace fh

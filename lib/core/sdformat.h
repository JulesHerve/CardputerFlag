// Reads the SD card folder that tools/export.py writes (see cardputer/DATA.md). The caller
// supplies the file access, so the same code runs on the device and in the tests.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "logic.h"
#include "quiz.h"

namespace fh {

constexpr int kSizes = 4;
enum ImageSize { kLarge = 0, kMedium = 1, kSmall = 2, kTiny = 3 };
constexpr uint16_t kTransparent = 0xF81F;

struct FlagInfo {
  std::string name, ratio;
  std::vector<int> packs;  // packs that have it, from the directory
  uint32_t offset[kSizes] = {};
  uint8_t w[kSizes] = {}, h[kSizes] = {};
  uint16_t tone = 0;
  bool inkText = false, shaped = false, collectable = false;
  std::vector<int> tinctures;
  int score10 = -1;  // depth x 10
  int rank = 0;
  int homePack = -1, homeRegion = -1;
  int looks[4] = {-1, -1, -1, -1};
  int level() const { return score10 < 0 ? 0 : levelForScore(score10 / 10.0); }
  int depth() const { return score10 < 0 ? 0 : int(jsRound(score10 / 10.0)); }
};

struct PackInfo {
  std::string id, title, subtitle, section, country, kind, tag, flagNote, disputedNote;
  std::vector<std::string> ignored;
  double niche = -1;
  int count = 0;
  int countryFlag = -1;
  int level = 1;
  int tier = 0;  // 0 free, 1 uncommon, 2 niche
  bool hasMap = true;
};

struct Region {
  std::string id, name, localName, note;
  std::vector<std::string> aliases;
  std::vector<std::string> homes;  // "packID/regionID" of other places with the same flag
  int flag = -1;
  double niche = -1;
  int rank = 0;
  int difficulty = 1;
  bool marker = false, excluded = false, quizzable = false;
  QRegion quiz() const;
};

struct PackData {
  std::vector<Region> regions;
  std::vector<uint16_t> byName, byNiche;
};

struct Category {
  std::string id, title;
  std::vector<int> flags, packs;
};

struct Tincture {
  std::string name;
  uint32_t color;
};

struct DailyFlag {
  int flag = -1, pack = -1, region = -1;
};

using ReadFn = std::function<bool(const std::string& name, uint32_t offset, void* into, uint32_t length)>;

/** A place as a pack's page lists it. */
struct ListPlace {
  std::string id, name;
  int16_t flag = -1;
  bool quizzable = false;
};

struct PackList {
  std::vector<ListPlace> places;
  std::vector<uint16_t> byName, byNiche;
};

class SdData {
 public:
  explicit SdData(ReadFn read) : read_(std::move(read)) {}
  /** Reads the manifest and pack index. False, with error(), if the card isn't usable. */
  bool open();
  const std::string& error() const { return error_; }
  const std::string& source() const { return source_; }

  int flagCount() const { return flags_; }
  int directoryCount() const { return directory_; }
  int packCount() const { return int(packs_.size()); }
  int rankedCount() const { return ranked_; }
  uint32_t fileSize(const std::string& name) const;

  FlagInfo flag(int index) const;
  const PackInfo& pack(int index) const { return packs_[index]; }
  int packIndex(const std::string& id) const;
  /** A whole pack: tens of KB. The screens use loadList, loadQuiz or region instead. */
  PackData loadPack(int index) const;
  PackList loadList(int pack) const;
  /** Just what a quiz asks about, far smaller than the pack: each place in the pack's order, and its flag. */
  void loadQuiz(int pack, std::vector<QRegion>& regions, std::vector<uint16_t>& flags) const;
  /** One place of a pack, without loading the rest. False if there's no such place. */
  bool region(int pack, int index, Region& out) const;
  /** Where the place with this id is in the pack, or -1. */
  int findRegion(int pack, const std::string& id) const;
  std::vector<Category> categories() const;
  std::vector<Tincture> tinctureTable() const;
  DailyFlag flagOfTheDay(int dayNo) const;
  /** The daily challenge's flags, each with its home pack (reads the whole flag table). */
  std::vector<PoolFlag> dailyPool() const;
  /** How many collectable flags there are at each level (1-5); index 0 unused. */
  std::vector<int> levelTotals() const;
  /** The collectable flags in any of these packs, in directory order. */
  std::vector<int> flagsInPacks(const std::vector<int>& packs) const;
  /** Calls fn(foldedText, flag) for each searchable flag until it returns false. */
  void search(const std::function<bool(const char*, int)>& fn) const;
  bool read(const std::string& name, uint32_t offset, void* into, uint32_t length) const {
    return read_(name, offset, into, length);
  }

 private:
  std::string text(const std::string& name) const;
  std::string cString(const std::string& name, uint32_t offset) const;

  ReadFn read_;
  std::string error_, source_, manifest_;
  std::vector<PackInfo> packs_;
  int flags_ = 0, directory_ = 0, ranked_ = 0, daily_ = 0;
};

std::vector<std::string> splitText(const std::string& text, char at);

}  // namespace fh

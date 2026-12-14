#include "sdformat.h"

#include <cstdlib>
#include <cstring>
#include <memory>

namespace fh {

namespace {

constexpr int kVersion = 1;
constexpr uint32_t kHeader = 12, kFlagRec = 66, kRegionRec = 34, kPackRec = 50;

uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
int none(uint16_t v) { return v == 0xFFFF ? -1 : int(v); }

bool headerOk(const uint8_t* h, const char* magic, uint32_t record) {
  return std::memcmp(h, magic, 4) == 0 && u16(h + 4) == kVersion && u16(h + 6) == record;
}

}  // namespace

std::vector<std::string> splitText(const std::string& text, char at) {
  std::vector<std::string> out;
  if (text.empty()) return out;
  size_t from = 0;
  while (true) {
    size_t to = text.find(at, from);
    out.push_back(text.substr(from, to == std::string::npos ? std::string::npos : to - from));
    if (to == std::string::npos) break;
    from = to + 1;
  }
  return out;
}

QRegion Region::quiz() const {
  QRegion q;
  q.id = id;
  q.name = name;
  q.aliases = aliases;
  q.difficulty = difficulty;
  q.quizzable = quizzable;
  q.niche = niche;
  return q;
}

uint32_t SdData::fileSize(const std::string& name) const {
  std::string key = "\nfile." + name + "=";
  size_t at = manifest_.find(key);
  return at == std::string::npos ? 0 : uint32_t(std::strtoul(manifest_.c_str() + at + key.size(), nullptr, 10));
}

std::string SdData::text(const std::string& name) const {
  std::string out(fileSize(name), '\0');
  if (out.empty() || !read_(name, 0, &out[0], uint32_t(out.size()))) return "";
  return out;
}

std::string SdData::cString(const std::string& name, uint32_t offset) const {
  std::string out;
  if (offset == 0) return out;
  uint32_t size = fileSize(name);
  char chunk[48];
  while (offset < size) {
    uint32_t n = std::min<uint32_t>(sizeof(chunk), size - offset);
    if (!read_(name, offset, chunk, n)) break;
    const char* end = static_cast<const char*>(std::memchr(chunk, 0, n));
    out.append(chunk, end ? size_t(end - chunk) : n);
    if (end) break;
    offset += n;
  }
  return out;
}

bool SdData::open() {
  // The manifest's own length isn't recorded anywhere: read it in pieces until a short one.
  manifest_.clear();
  char chunk[64];
  for (uint32_t at = 0; at < 16384;) {
    uint32_t n = sizeof(chunk);
    while (n > 0 && !read_("manifest.txt", at, chunk, n)) n /= 2;
    if (n == 0) break;
    manifest_.append(chunk, n);
    at += n;
  }
  if (manifest_.compare(0, 9, "version=1") != 0) {
    error_ = manifest_.empty() ? "No /fh/manifest.txt" : "Card data is a different version";
    return false;
  }
  auto value = [&](const char* key) {
    size_t at = manifest_.find(std::string("\n") + key + "=");
    if (at == std::string::npos) return std::string();
    at += std::strlen(key) + 2;
    return manifest_.substr(at, manifest_.find('\n', at) - at);
  };
  source_ = value("source");
  flags_ = std::atoi(value("flags").c_str());
  directory_ = std::atoi(value("directory").c_str());
  ranked_ = std::atoi(value("ranked").c_str());
  daily_ = std::atoi(value("daily").c_str());

  uint8_t header[kHeader];
  if (!read_("flags.bin", 0, header, kHeader) || !headerOk(header, "FHFL", kFlagRec)) {
    error_ = "flags.bin is missing or damaged";
    return false;
  }
  std::string table = text("packs.bin"), strings = text("packs.str");
  if (table.size() < kHeader || strings.empty() ||
      !headerOk(reinterpret_cast<const uint8_t*>(table.data()), "FHPK", kPackRec)) {
    error_ = "packs.bin is missing or damaged";
    return false;
  }
  const uint8_t* base = reinterpret_cast<const uint8_t*>(table.data());
  uint32_t count = u32(base + 8);
  if (table.size() < kHeader + count * kPackRec) {
    error_ = "packs.bin is cut short";
    return false;
  }
  packs_.clear();
  packs_.reserve(count);
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t* r = base + kHeader + i * kPackRec;
    auto s = [&](int field) {
      uint32_t offset = u32(r + field * 4);
      return offset < strings.size() ? std::string(strings.c_str() + offset) : std::string();
    };
    PackInfo p;
    p.id = s(0);
    p.title = s(1);
    p.subtitle = s(2);
    p.section = s(3);
    p.country = s(4);
    p.kind = s(5);
    p.tag = s(6);
    p.flagNote = s(7);
    p.disputedNote = s(8);
    p.ignored = splitText(s(9), '\n');
    p.niche = u16(r + 40) == 0xFFFF ? -1 : u16(r + 40) / 10.0;
    p.count = u16(r + 42);
    p.countryFlag = none(u16(r + 44));
    p.level = r[46];
    p.tier = r[47];
    p.hasMap = r[48] != 0;
    packs_.push_back(std::move(p));
  }
  return true;
}

int SdData::packIndex(const std::string& id) const {
  for (size_t i = 0; i < packs_.size(); i++)
    if (packs_[i].id == id) return int(i);
  return -1;
}

FlagInfo SdData::flag(int index) const {
  FlagInfo f;
  uint8_t r[kFlagRec];
  if (index < 0 || index >= flags_ || !read_("flags.bin", kHeader + uint32_t(index) * kFlagRec, r, kFlagRec)) return f;
  f.name = cString("flags.str", u32(r));
  f.ratio = cString("flags.str", u32(r + 4));
  for (const auto& p : splitText(cString("flags.str", u32(r + 8)), ',')) f.packs.push_back(std::atoi(p.c_str()));
  for (int i = 0; i < kSizes; i++) {
    f.offset[i] = u32(r + 12 + i * 4);
    f.w[i] = r[28 + i * 2];
    f.h[i] = r[29 + i * 2];
  }
  f.tone = u16(r + 36);
  f.inkText = r[38] & 1;
  f.shaped = r[38] & 2;
  f.collectable = r[38] & 4;
  for (int i = 0; i < r[39] && i < 9; i++) f.tinctures.push_back(r[40 + i]);
  f.score10 = none(u16(r + 50));
  f.rank = u16(r + 52);
  f.homePack = none(u16(r + 54));
  f.homeRegion = none(u16(r + 56));
  for (int i = 0; i < 4; i++) f.looks[i] = none(u16(r + 58 + i * 2));
  return f;
}

namespace {

std::string packFile(int index) { return "p/" + std::to_string(index) + ".bin"; }

/** A region's record; `text(offset)` reads one of its strings. */
template <class Text>
Region parseRegion(const uint8_t* r, Text text) {
  auto s = [&](int field) { return text(u32(r + field * 4)); };
  Region region;
  region.id = s(0);
  region.name = s(1);
  region.localName = s(2);
  region.aliases = splitText(s(3), '\n');
  region.note = s(4);
  region.homes = splitText(s(5), '\n');
  region.flag = none(u16(r + 24));
  region.niche = u16(r + 26) == 0xFFFF ? -1 : u16(r + 26) / 10.0;
  region.rank = u16(r + 28);
  region.difficulty = r[30];
  region.marker = r[31] & 1;
  region.excluded = r[31] & 2;
  region.quizzable = r[31] & 4;
  return region;
}

/**
 * A pack file read in pieces, so that it never takes one big block of memory: the records at
 * once, the strings through a small window (they're stored in the records' order).
 */
class PackReader {
 public:
  PackReader(const ReadFn& read, std::string name, uint32_t size) : read_(read), name_(std::move(name)), size_(size) {}

  bool open() {
    uint8_t header[kHeader];
    if (size_ < kHeader || !read_(name_, 0, header, kHeader) || !headerOk(header, "FHRG", kRegionRec)) return false;
    count = u32(header + 8);
    strings_ = kHeader + count * (kRegionRec + 4);
    if (size_ < strings_) return false;
    records_.resize(size_t(count) * kRegionRec);
    return count == 0 || read_(name_, kHeader, records_.data(), uint32_t(records_.size()));
  }

  const uint8_t* record(uint32_t i) const { return records_.data() + size_t(i) * kRegionRec; }

  /** The record's string in this field (0 id, 1 name, 3 aliases). */
  std::string text(uint32_t i, int field) {
    std::string out;
    uint32_t offset = u32(record(i) + field * 4);
    if (offset == 0) return out;  // the empty string
    for (uint32_t at = strings_ + offset; at < size_;) {
      if (at < start_ || at >= start_ + length_) {
        start_ = at;
        length_ = std::min<uint32_t>(sizeof(window_), size_ - at);
        if (!read_(name_, start_, window_, length_)) {
          length_ = 0;
          break;
        }
      }
      const char* from = window_ + (at - start_);
      const uint32_t left = start_ + length_ - at;
      const char* end = static_cast<const char*>(std::memchr(from, 0, left));
      out.append(from, end ? size_t(end - from) : left);
      if (end) break;
      at += left;
    }
    return out;
  }

  /** The two orders after the records: by name, then by depth. */
  void orders(std::vector<uint16_t>& byName, std::vector<uint16_t>& byNiche) {
    for (int which = 0; which < 2; which++) {
      std::vector<uint16_t>& into = which ? byNiche : byName;
      into.resize(count);
      if (count && !read_(name_, kHeader + count * (kRegionRec + 2 * which), into.data(), count * 2)) into.clear();
    }
  }

  uint32_t count = 0;

 private:
  const ReadFn& read_;
  std::string name_;
  uint32_t size_, strings_ = 0, start_ = 0, length_ = 0;
  std::vector<uint8_t> records_;
  char window_[512];
};

}  // namespace

PackData SdData::loadPack(int index) const {
  PackData data;
  std::string file = text(packFile(index));
  if (file.size() < kHeader || !headerOk(reinterpret_cast<const uint8_t*>(file.data()), "FHRG", kRegionRec)) return data;
  const uint8_t* base = reinterpret_cast<const uint8_t*>(file.data());
  uint32_t count = u32(base + 8);
  size_t strings = kHeader + size_t(count) * (kRegionRec + 4);
  if (file.size() < strings) return data;
  data.regions.reserve(count);
  for (uint32_t i = 0; i < count; i++)
    data.regions.push_back(parseRegion(base + kHeader + i * kRegionRec, [&](uint32_t offset) {
      return strings + offset < file.size() ? std::string(file.c_str() + strings + offset) : std::string();
    }));
  const uint8_t* order = base + kHeader + count * kRegionRec;
  data.byName.reserve(count);
  data.byNiche.reserve(count);
  for (uint32_t i = 0; i < count; i++) data.byName.push_back(u16(order + i * 2));
  for (uint32_t i = 0; i < count; i++) data.byNiche.push_back(u16(order + (count + i) * 2));
  return data;
}

PackList SdData::loadList(int pack) const {
  PackList list;
  const std::string name = packFile(pack);
  PackReader reader(read_, name, fileSize(name));
  if (!reader.open()) return list;
  list.places.reserve(reader.count);
  for (uint32_t i = 0; i < reader.count; i++) {
    const uint8_t* r = reader.record(i);
    ListPlace place;
    place.id = reader.text(i, 0);
    place.name = reader.text(i, 1);
    place.flag = int16_t(none(u16(r + 24)));
    place.quizzable = r[31] & 4;
    list.places.push_back(std::move(place));
  }
  reader.orders(list.byName, list.byNiche);
  return list;
}

void SdData::loadQuiz(int pack, std::vector<QRegion>& regions, std::vector<uint16_t>& flags) const {
  regions.clear();
  flags.clear();
  const std::string name = packFile(pack);
  PackReader reader(read_, name, fileSize(name));
  if (!reader.open()) return;
  regions.reserve(reader.count);
  flags.reserve(reader.count);
  for (uint32_t i = 0; i < reader.count; i++) {
    const uint8_t* r = reader.record(i);
    QRegion q;
    q.id = reader.text(i, 0);
    q.name = reader.text(i, 1);
    q.aliases = splitText(reader.text(i, 3), '\n');
    q.niche = u16(r + 26) == 0xFFFF ? -1 : u16(r + 26) / 10.0;
    q.difficulty = r[30];
    q.quizzable = r[31] & 4;
    flags.push_back(u16(r + 24));  // 0xFFFF for no flag
    regions.push_back(std::move(q));
  }
}

bool SdData::region(int pack, int index, Region& out) const {
  const std::string name = packFile(pack);
  uint8_t header[kHeader], r[kRegionRec];
  if (index < 0 || !read_(name, 0, header, kHeader) || !headerOk(header, "FHRG", kRegionRec)) return false;
  uint32_t count = u32(header + 8);
  if (uint32_t(index) >= count || !read_(name, kHeader + uint32_t(index) * kRegionRec, r, kRegionRec)) return false;
  const uint32_t strings = kHeader + count * (kRegionRec + 4);
  out = parseRegion(r, [&](uint32_t offset) { return cString(name, strings + offset); });
  return true;
}

int SdData::findRegion(int pack, const std::string& id) const {
  const std::string name = packFile(pack);
  PackReader reader(read_, name, fileSize(name));
  if (!reader.open()) return -1;
  for (uint32_t i = 0; i < reader.count; i++)
    if (reader.text(i, 0) == id) return int(i);
  return -1;
}

std::vector<Category> SdData::categories() const {
  std::vector<Category> out;
  for (const auto& line : splitText(text("cats.tsv"), '\n')) {
    auto f = splitText(line, '\t');
    if (f.size() < 4) continue;
    Category c;
    c.id = f[0];
    c.title = f[1];
    for (const auto& v : splitText(f[2], ',')) c.flags.push_back(std::atoi(v.c_str()));
    for (const auto& v : splitText(f[3], ',')) c.packs.push_back(std::atoi(v.c_str()));
    out.push_back(std::move(c));
  }
  return out;
}

std::vector<Tincture> SdData::tinctureTable() const {
  std::vector<Tincture> out;
  for (const auto& line : splitText(text("tinct.tsv"), '\n')) {
    auto f = splitText(line, '\t');
    if (f.size() < 2 || f[1].empty()) continue;
    out.push_back({f[0], uint32_t(std::strtoul(f[1].c_str() + (f[1][0] == '#'), nullptr, 16))});
  }
  return out;
}

DailyFlag SdData::flagOfTheDay(int dayNo) const {
  DailyFlag d;
  if (daily_ <= 0) return d;
  int index = ((dayNo % daily_) + daily_) % daily_;
  uint8_t r[6];
  if (read_("daily.bin", kHeader + uint32_t(index) * 6, r, 6)) d = {none(u16(r)), none(u16(r + 2)), none(u16(r + 4))};
  return d;
}

std::vector<PoolFlag> SdData::dailyPool() const {
  std::vector<PoolFlag> out;
  std::vector<uint16_t> home(flags_, 0xFFFF);
  constexpr int kChunk = 48;  // records read at a time
  std::unique_ptr<uint8_t[]> buffer(new uint8_t[kChunk * kFlagRec]);
  for (int at = 0; at < flags_; at += kChunk) {
    int n = std::min(kChunk, flags_ - at);
    if (!read_("flags.bin", kHeader + uint32_t(at) * kFlagRec, buffer.get(), uint32_t(n) * kFlagRec)) return out;
    for (int i = 0; i < n; i++) home[at + i] = u16(buffer.get() + i * kFlagRec + 54);
  }
  uint32_t size = fileSize("pool.bin");
  if (size < kHeader) return out;
  out.reserve((size - kHeader) / 4);
  for (uint32_t at = kHeader; at + 4 <= size;) {
    uint32_t n = std::min<uint32_t>(kChunk * kFlagRec / 4, (size - at) / 4);
    if (!read_("pool.bin", at, buffer.get(), n * 4)) break;
    for (uint32_t i = 0; i < n; i++) {
      int flag = u16(buffer.get() + i * 4);
      out.push_back({int16_t(flag), int16_t(u16(buffer.get() + i * 4 + 2)), flag < flags_ ? int16_t(home[flag]) : int16_t(-1)});
    }
    at += n * 4;
  }
  return out;
}

std::vector<int> SdData::levelTotals() const {
  std::vector<int> totals(kNicheLevels + 1, 0);
  constexpr int kChunk = 48;
  std::unique_ptr<uint8_t[]> buffer(new uint8_t[kChunk * kFlagRec]);
  for (int at = 0; at < directory_; at += kChunk) {
    int n = std::min(kChunk, directory_ - at);
    if (!read_("flags.bin", kHeader + uint32_t(at) * kFlagRec, buffer.get(), uint32_t(n) * kFlagRec)) break;
    for (int i = 0; i < n; i++) {
      int score10 = u16(buffer.get() + i * kFlagRec + 50);
      if (score10 != 0xFFFF) totals[levelForScore(score10 / 10.0)]++;
    }
  }
  return totals;
}

std::vector<int> SdData::flagsInPacks(const std::vector<int>& packs) const {
  std::vector<bool> wanted(packs_.size(), false), has(flags_, false);
  for (int p : packs)
    if (p >= 0 && p < int(wanted.size())) wanted[p] = true;
  for (const auto& line : splitText(text("packflags.tsv"), '\n')) {
    auto f = splitText(line, '\t');
    if (f.size() < 2) continue;
    int pack = std::atoi(f[0].c_str());
    if (pack < 0 || pack >= int(wanted.size()) || !wanted[pack]) continue;
    for (const auto& v : splitText(f[1], ',')) {
      int flag = std::atoi(v.c_str());
      if (flag >= 0 && flag < flags_) has[flag] = true;
    }
  }
  std::vector<int> out;
  for (int i = 0; i < directory_; i++)
    if (has[i]) out.push_back(i);
  return out;
}

void SdData::search(const std::function<bool(const char*, int)>& fn) const {
  uint32_t size = fileSize("search.tsv");
  char chunk[512];
  std::string line;
  for (uint32_t at = 0; at < size;) {
    uint32_t n = std::min<uint32_t>(sizeof(chunk), size - at);
    if (!read_("search.tsv", at, chunk, n)) return;
    for (uint32_t i = 0; i < n; i++) {
      if (chunk[i] != '\n') {
        line += chunk[i];
        continue;
      }
      size_t tab = line.find('\t');
      if (tab != std::string::npos) {
        line[tab] = '\0';
        if (!fn(line.c_str(), std::atoi(line.c_str() + tab + 1))) return;
      }
      line.clear();
    }
    at += n;
  }
}

}  // namespace fh

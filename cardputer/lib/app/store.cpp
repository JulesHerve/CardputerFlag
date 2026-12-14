#include "store.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace fh {

namespace {

using Fields = std::vector<std::string>;

// One line at a time: splitting a whole file first takes several times its size in memory.
template <class Fn>
void eachRow(const std::string& text, size_t fields, Fn fn) {
  for (size_t from = 0; from < text.size();) {
    size_t to = text.find('\n', from);
    if (to == std::string::npos) to = text.size();
    const std::string line = text.substr(from, to - from);
    from = to + 1;
    Fields f = splitText(line, '\t');
    if (!line.empty() && line.back() == '\t') f.push_back("");
    if (f.size() >= fields) fn(f);
  }
}

std::vector<Fields> rows(const std::string& text, size_t fields) {
  std::vector<Fields> out;
  eachRow(text, fields, [&](Fields& f) { out.push_back(std::move(f)); });
  return out;
}

std::string num(int64_t v) { return std::to_string(static_cast<long long>(v)); }
std::string num(double v) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.17g", v);
  return buffer;
}
int64_t integer(const std::string& s) { return std::strtoll(s.c_str(), nullptr, 10); }

std::string line(const Fields& fields) {
  std::string out;
  for (const auto& f : fields) out += f + '\t';
  out.back() = '\n';
  return out;
}

}  // namespace

void Store::load() {
  settings = Settings();
  for (const auto& f : rows(platform_.load("settings"), 2)) {
    const std::string &key = f[0], &value = f[1];
    if (key == "dark") settings.dark = value == "1";
    else if (key == "sound") settings.sound = value == "1";
    else if (key == "brightness") settings.brightness = int(integer(value));
    else if (key == "idle") settings.idleMinutes = int(integer(value));
    else if (key == "tz") settings.timeZone = value;
    else if (key == "niches") settings.niches = splitText(value, ','), settings.nichesChosen = true;
  }
  favourites.clear();
  for (const auto& f : rows(platform_.load("favs"), 5))
    favourites.push_back({f[0], f[1], integer(f[2]), int(integer(f[3])), int(integer(f[4]))});
  sessions.clear();
  for (const auto& f : rows(platform_.load("results"), 10)) {
    Session s;
    s.pack = f[0];
    s.mode = int(integer(f[1]));
    s.correct = int(integer(f[2]));
    s.total = int(integer(f[3]));
    s.bestStreak = int(integer(f[4]));
    s.date = integer(f[5]);
    s.day = int(integer(f[6]));
    s.isDaily = f[7] == "1";
    s.isHard = f[8] == "1";
    s.isSprint = f[9] == "1";
    sessions.push_back(s);
  }
  summary_.clear();
  packsWithRecords_.clear();
  for (const auto& f : rows(platform_.load("sum"), 2)) {
    packsWithRecords_.push_back(f[0]);
    summary_[f[0]] = int(integer(f[1]));
  }
  earned_.clear();
  for (const auto& id : splitText(platform_.load("earned"), '\n'))
    if (!id.empty()) earned_.insert(id);
}

void Store::saveSettings() {
  std::string out = line({"dark", settings.dark ? "1" : "0"}) + line({"sound", settings.sound ? "1" : "0"}) +
                    line({"brightness", num(int64_t(settings.brightness))}) +
                    line({"idle", num(int64_t(settings.idleMinutes))}) + line({"tz", settings.timeZone});
  if (settings.nichesChosen) {
    std::string joined;
    for (const auto& n : settings.niches) joined += (joined.empty() ? "" : ",") + n;
    out += line({"niches", joined});
  }
  platform_.save("settings", out);
}

// A pack's progress is split over a few files, so that saving an answer rewrites only a little:
// there isn't the memory to hold a big pack's progress as one piece of text.
namespace {

std::string shardFile(const std::string& pack, int shard) { return "r_" + pack + "_" + std::to_string(shard); }

std::string shardOf(const std::string& pack, const std::string& region, int shards) {
  uint32_t hash = 0;
  for (unsigned char c : region) hash = hash * 31 + c;
  return shardFile(pack, int(hash % shards));
}

Record recordFrom(const Fields& f) {
  Record r;
  r.state.ease = std::strtod(f[1].c_str(), nullptr);
  r.state.intervalDays = int(integer(f[2]));
  r.state.repetitions = int(integer(f[3]));
  r.state.lapses = int(integer(f[4]));
  r.state.due = integer(f[5]);
  r.state.lastReviewed = integer(f[6]);
  r.state.typed = f[7] == "1";
  r.correct = int(integer(f[8]));
  r.incorrect = int(integer(f[9]));
  r.learnedAt = integer(f[10]);
  r.flag = int(integer(f[11]));
  r.score10 = int(integer(f[12]));
  r.rank = int(integer(f[13]));
  return r;
}

std::string recordLine(const std::string& region, const Record& r) {
  return line({region, num(r.state.ease), num(int64_t(r.state.intervalDays)), num(int64_t(r.state.repetitions)),
               num(int64_t(r.state.lapses)), num(r.state.due), num(r.state.lastReviewed), r.state.typed ? "1" : "0",
               num(int64_t(r.correct)), num(int64_t(r.incorrect)), num(r.learnedAt), num(int64_t(r.flag)),
               num(int64_t(r.score10)), num(int64_t(r.rank))});
}

}  // namespace

Records Store::shardRecords(const std::string& pack, int shard) const {
  Records out;
  eachRow(platform_.load(shardFile(pack, shard)), 14, [&](const Fields& f) { out[f[0]] = recordFrom(f); });
  return out;
}

Records Store::records(const std::string& pack) const {
  Records out;
  if (!summary_.count(pack)) return out;  // never studied: there are no files to read
  for (int shard = 0; shard < kShards; shard++)
    eachRow(platform_.load(shardFile(pack, shard)), 14, [&](const Fields& f) { out[f[0]] = recordFrom(f); });
  return out;
}

bool Store::record(const std::string& pack, const std::string& region, Record& out) const {
  if (!summary_.count(pack)) return false;
  bool found = false;
  eachRow(platform_.load(shardOf(pack, region, kShards)), 14, [&](const Fields& f) {
    if (f[0] == region) out = recordFrom(f), found = true;
  });
  return found;
}

std::map<std::string, ReviewState> Store::states(const std::string& pack) const {
  std::map<std::string, ReviewState> out;
  if (!summary_.count(pack)) return out;
  // Straight from the files: building the full records first would take twice the memory.
  for (int shard = 0; shard < kShards; shard++)
    eachRow(platform_.load(shardFile(pack, shard)), 14, [&](const Fields& f) { out[f[0]] = recordFrom(f).state; });
  return out;
}

void Store::saveSummary() {
  std::string out;
  for (const auto& entry : summary_) out += line({entry.first, num(int64_t(entry.second))});
  platform_.save("sum", out);
}

void Store::applyReview(const std::string& pack, const Region& region, Grade grade, bool typed) {
  const std::string file = shardOf(pack, region.id, kShards);
  // The file is edited as text: turning it all into records and back takes several times the memory.
  std::string saved = platform_.load(file);
  const std::string key = region.id + '\t';
  size_t from = 0;
  while (from < saved.size() && saved.compare(from, key.size(), key) != 0) {
    size_t end = saved.find('\n', from);
    from = end == std::string::npos ? saved.size() : end + 1;
  }
  size_t to = saved.find('\n', from);
  to = to == std::string::npos ? saved.size() : to + 1;
  Record r;
  bool found = false;
  eachRow(saved.substr(from, to - from), 14, [&](const Fields& f) { r = recordFrom(f), found = true; });
  int64_t now = platform_.now();
  if (!found) r.state = initialReviewState(now);
  const bool knew = found && masteryOf(r.state) >= Mastery::Familiar;
  r.state = review(r.state, grade, now, typed);
  if (isCorrectGrade(grade)) r.correct++;
  else r.incorrect++;
  if (r.learnedAt < 0 && masteryOf(r.state) >= Mastery::Familiar) r.learnedAt = now;
  r.flag = region.flag;
  r.score10 = region.niche < 0 ? 0 : int(jsRound(region.niche * 10));
  r.rank = region.rank;
  saved.replace(from, to - from, recordLine(region.id, r));
  platform_.save(file, saved);
  if (!summary_.count(pack)) packsWithRecords_.push_back(pack);
  summary_[pack] += int(masteryOf(r.state) >= Mastery::Familiar) - int(knew);
  saveSummary();
}

void Store::recordReview(int pack, const Region& region, Grade grade, bool typed) {
  applyReview(sd_.pack(pack).id, region, grade, typed);
  // The same flag in another pack is the same thing learned.
  for (const auto& home : region.homes) {
    size_t slash = home.find('/');
    int other = slash == std::string::npos ? -1 : sd_.packIndex(home.substr(0, slash));
    if (other < 0) continue;
    Region r;
    if (sd_.region(other, sd_.findRegion(other, home.substr(slash + 1)), r)) applyReview(sd_.pack(other).id, r, grade, typed);
  }
}

void Store::resetPack(const std::string& pack) {
  for (int shard = 0; shard < kShards; shard++) platform_.remove(shardFile(pack, shard));
  summary_.erase(pack);
  packsWithRecords_.erase(std::remove(packsWithRecords_.begin(), packsWithRecords_.end(), pack), packsWithRecords_.end());
  saveSummary();
}

int Store::familiar(const std::string& pack) const {
  auto found = summary_.find(pack);
  return found == summary_.end() ? 0 : found->second;
}

bool Store::isFavourite(const std::string& pack, const std::string& region) const {
  for (const auto& f : favourites)
    if (f.pack == pack && f.region == region) return true;
  return false;
}

bool Store::isFavouriteFlag(int flag) const {
  for (const auto& f : favourites)
    if (f.flag == flag) return true;
  return false;
}

bool Store::toggleFavourite(int pack, const Region& region) {
  const std::string& packID = sd_.pack(pack).id;
  bool adding = !isFavourite(packID, region.id);
  // The places that share this flag keep in step.
  std::vector<std::pair<std::string, std::string>> places{{packID, region.id}};
  for (const auto& home : region.homes) {
    size_t slash = home.find('/');
    if (slash != std::string::npos) places.push_back({home.substr(0, slash), home.substr(slash + 1)});
  }
  for (const auto& place : places) {
    bool has = isFavourite(place.first, place.second);
    if (adding && !has) {
      favourites.push_back({place.first, place.second, platform_.now(), region.flag,
                            region.niche < 0 ? 0 : int(jsRound(region.niche * 10))});
    } else if (!adding && has) {
      favourites.erase(std::remove_if(favourites.begin(), favourites.end(),
                                      [&](const Favourite& f) { return f.pack == place.first && f.region == place.second; }),
                       favourites.end());
    }
  }
  saveFavourites();
  return adding;
}

void Store::saveFavourites() {
  std::string out;
  for (const auto& f : favourites)
    out += line({f.pack, f.region, num(f.createdAt), num(int64_t(f.flag)), num(int64_t(f.score10))});
  platform_.save("favs", out);
}

void Store::addSession(Session s) {
  sessions.push_back(s);
  std::string out;
  for (const auto& r : sessions)
    out += line({r.pack, num(int64_t(r.mode)), num(int64_t(r.correct)), num(int64_t(r.total)), num(int64_t(r.bestStreak)),
                 num(r.date), num(int64_t(r.day)), r.isDaily ? "1" : "0", r.isHard ? "1" : "0", r.isSprint ? "1" : "0"});
  platform_.save("results", out);
}

std::set<int> Store::practiceDays() const {
  std::set<int> days;
  for (const auto& s : sessions) days.insert(s.day);
  return days;
}

std::vector<DailyResult> Store::dailyResults() const {
  std::vector<DailyResult> out;
  for (const auto& s : sessions)
    if (s.isDaily) out.push_back({s.day, s.correct, s.total, true, s.isHard});
  return out;
}

AchievementStats Store::stats(int today) const {
  StatsBuilder builder(sd_.rankedCount());
  eachRecord([&](const std::string& pack, const std::string&, const Record& r) {
    builder.review(pack, r.flag, masteryOf(r.state), r.score10 / 10.0, r.rank);
  });
  for (const auto& s : sessions)
    builder.result({s.pack, s.mode, s.correct, s.total, s.bestStreak, s.day, s.isDaily, s.isSprint});
  // The favourites shelf: one of each flag.
  ShelfStats shelf;
  std::set<int> flags;
  std::map<std::string, int> perPack, sizes;
  for (const auto& f : favourites) {
    perPack[f.pack]++;
    if (flags.insert(f.flag).second && levelForScore(f.score10 / 10.0) == kNicheLevels) shelf.singularOnShelf++;
  }
  shelf.shelfCount = int(flags.size());
  for (int i = 0; i < sd_.packCount(); i++) {
    const PackInfo& p = sd_.pack(i);
    sizes[p.id] = p.count;
    if (p.count > 0 && perPack.count(p.id) && perPack[p.id] >= p.count) shelf.packsOnShelf++;
  }
  return builder.finish(int(favourites.size()), sizes, shelf, today);
}

std::vector<std::string> Store::newAchievements(int today) {
  AchievementStats s = stats(today);
  std::vector<std::string> titles;
  for (const auto& a : achievements())
    if (a.value(s) >= a.goal && earned_.insert(a.id).second) titles.push_back(a.title);
  if (!titles.empty()) {
    std::string out;
    for (const auto& id : earned_) out += id + "\n";
    platform_.save("earned", out);
  }
  return titles;
}

}  // namespace fh

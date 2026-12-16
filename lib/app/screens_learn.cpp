// Learn: categories, search, a pack and a flag's page.
#include <algorithm>
#include <cstring>

#include "map.h"
#include "matcher.h"
#include "screens.h"

namespace fh {

// Every pack is open: this Cardputer belongs to the app's author. Build with -DFH_UNLOCK_ALL=0
// to lock the paid tiers, as a build for anyone else would need.
#ifndef FH_UNLOCK_ALL
#define FH_UNLOCK_ALL 1
#endif

bool isUnlocked(const PackInfo& pack) { return FH_UNLOCK_ALL || pack.tier == 0; }

static const char* tierName(int tier) { return tier == 1 ? "Uncommon" : "Niche"; }

void drawField(App& app, const std::string& text, const std::string& placeholder, int x, int y, int w, int h, bool secret) {
  Canvas& c = app.canvas;
  c.card(x, y, w, h, 9, app.colors.card, app.colors.text, 2);
  std::string shown = secret ? std::string(text.size(), '*') : text;
  const int baseline = y + (h + F19B.cap + 1) / 2;
  if (shown.empty()) {
    c.fill(x + 11, baseline - F19B.cap - 1, 1, F19B.cap + 4, app.colors.text);
    c.textFit(F15B, placeholder, x + 15, baseline - 1, app.colors.text3, w - 24);
    return;
  }
  // The end of the text stays visible.
  while (c.width(F19B, shown) > w - 26 && !shown.empty()) shown.erase(0, 1);
  const int width = c.text(F19B, shown, x + 11, baseline, app.colors.text);
  c.fill(x + 12 + width, baseline - F19B.cap - 1, 2, F19B.cap + 4, app.colors.text);
}

/** The shorter names the lists use for a few long titles. */
static std::string listTitle(const std::string& title) {
  if (title == "States, counties & towns") return "States & towns";
  if (title == "United Kingdom \xE2\x80\x94 Countries") return "United Kingdom";
  if (title.rfind("Partially Recognised", 0) == 0) return "Partially Recognised";
  return title;
}

namespace {

std::string countLabel(int n, const char* one) { return formatCount(n) + " " + one + (n == 1 ? "" : "s"); }

// ---- Learn ----

class LearnScreen : public ListScreen {
 public:
  explicit LearnScreen(App& app) : ListScreen(app), categories_(app.sd.categories()) { resume(); }
  int tab() const override { return 0; }

  void resume() override {
    learned_.clear();
    for (const auto& category : categories_) {
      int known = 0, total = 0;
      for (int pack : category.packs) {
        known += app.store.familiar(app.sd.pack(pack).id);
        total += app.sd.pack(pack).count;
      }
      learned_.push_back(total ? float(known) / total : 0);
    }
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTabs(app, 0);
    // Without the key bar the rows spread into its space.
    const int pitch = app.bottom() < kHeight ? 34 : 39, high = pitch - 1;
    const int visible = (app.bottom() - 36 + 1) / pitch, count = int(categories_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 36 + row * pitch;
      const Category& category = categories_[i];
      const bool on = i == selected_;
      const uint16_t text = on ? app.colors.onTint : app.colors.text;
      drawRow(app, y, high, on);
      for (int k = 0; k < 2 && k < int(category.flags.size()); k++)
        app.drawFlag(category.flags[k], 12 + k * 33, y + (high - 17) / 2, 26, 17);
      const std::string packs = std::to_string(category.packs.size());
      const int right = 298 - c.width(F15, packs);
      const std::string title = listTitle(category.title);
      const Font& font = c.width(F17B, title) <= right - 82 ? F17B : F15B;
      c.textFit(font, title, 76, y + (high + font.cap + 1) / 2, text, right - 82);
      c.text(F15, packs, right, y + (high + F15.cap + 1) / 2, on ? app.colors.onTint : app.colors.text2);
      drawChevron(app, 303, y + high / 2 - 4, on ? app.colors.onTint : app.colors.text2);
      drawProgress(app, 76, y + high - 5, 200, 4, learned_[i], on ? app.colors.onTint : app.colors.tint,
                   on ? kGrey500 : app.colors.card);
    }
  }

  std::vector<Hint> hints() override { return {{"; .", "choose"}, {"ok", "open"}, {"/", "search"}, {"0", "settings"}}; }

  void key(const KeyEvent& e) override;

 private:
  std::vector<Category> categories_;
  std::vector<float> learned_;
};

// ---- A category's packs ----

class CategoryScreen : public ListScreen {
 public:
  CategoryScreen(App& app, Category category) : ListScreen(app), category_(std::move(category)) {
    // Free packs first, then each tier; by title inside a tier (they arrive by title).
    std::stable_sort(category_.packs.begin(), category_.packs.end(),
                     [&](int a, int b) { return app.sd.pack(a).tier < app.sd.pack(b).tier; });
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int known = 0, total = 0;
    for (int pack : category_.packs) {
      known += app.store.familiar(app.sd.pack(pack).id);
      total += app.sd.pack(pack).count;
    }
    drawTitle(app, listTitle(category_.title),
              countLabel(int(category_.packs.size()), "pack") + " · " +
                  std::to_string(total ? int(jsRound(100.0 * known / total)) : 0) + "% learned");
    const int visible = (app.bottom() - 43 + 3) / 55, count = int(category_.packs.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 43 + row * 55;
      const PackInfo& pack = app.sd.pack(category_.packs[i]);
      const bool on = i == selected_;
      const uint16_t text = on ? app.colors.onTint : app.colors.text, soft = on ? app.colors.onTint : app.colors.text2;
      drawRow(app, y, 52, on);
      if (pack.countryFlag >= 0) app.drawFlag(pack.countryFlag, 12, y + 13, 38, 26);
      else c.round(14, y + 16, 34, 20, 3, app.colors.specimen);
      const std::string title = listTitle(pack.title);
      const Font& font = c.width(F17B, title) <= 214 ? F17B : F15B;
      c.textFit(font, title, 56, y + 22, text, 214);
      // Nicheness: the pack's level on the five-dash meter.
      drawLadder(app, 56, y + 29, levelForScore(std::max(0.0, pack.niche)), 12, text,
                 on ? kGrey500 : app.colors.card);
      const int familiar = app.store.familiar(pack.id);
      const float share = pack.count ? float(familiar) / pack.count : 0;
      drawProgress(app, 56, y + 39, 190, 7, share, on ? app.colors.onTint : app.colors.tint,
                   on ? kGrey500 : app.colors.card);
      c.text(F14B, std::to_string(int(jsRound(100 * share))) + "%", 253, y + 47, text);
      if (isUnlocked(pack)) c.text(F15B, std::to_string(pack.count), 308, y + 32, soft, Align::Right);
      else drawLock(app, 298, y + 20, soft);
    }
    drawScrollMarks(app, first_, visible, count, 45, app.bottom() - 4);
  }

  std::vector<Hint> hints() override { return {{"; .", "choose"}, {"ok", "open"}, {"`", "back"}}; }

  void key(const KeyEvent& e) override {
    if (move(e, int(category_.packs.size()))) return;
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && !category_.packs.empty()) openPack(app, category_.packs[selected_]);
  }

 private:
  Category category_;
};

// ---- Search ----

class SearchScreen : public ListScreen {
 public:
  using ListScreen::ListScreen;
  TextMode textMode() const override { return TextMode::Name; }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawField(app, field_.text, "Search flags and packs", 6, 11, 308, 37);
    const int visible = (app.bottom() - 54 + 1) / 43, count = int(results_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 54 + row * 43;
      const Result& r = results_[i];
      const bool on = i == selected_;
      const uint16_t text = on ? app.colors.onTint : app.colors.text;
      drawRow(app, y, 42, on);
      if (r.pack >= 0) {
        const PackInfo& pack = app.sd.pack(r.pack);
        if (pack.countryFlag >= 0) app.drawFlag(pack.countryFlag, 12, y + 9, 36, 24);
        else c.round(14, y + 12, 32, 18, 3, app.colors.specimen);
        c.textFit(F19B, pack.title, 54, y + 28, text, 214);
        c.text(F14, "pack", 308, y + 27, on ? app.colors.onTint : app.colors.text2, Align::Right);
      } else {
        app.drawFlag(r.flag, 12, y + 9, 36, 24);
        c.textFit(F19B, app.flag(r.flag).name, 54, y + 28, text, 254);
      }
    }
    if (results_.empty())
      c.text(F17B, field_.text.empty() ? "Type a flag, a place or a pack" : "Nothing found", kWidth / 2, 122,
             app.colors.text2, Align::Center);
    drawScrollMarks(app, first_, visible, count, 56, app.bottom() - 4);
  }

  std::vector<Hint> hints() override {
    return {{"a-z", "type"}, {"; .", "choose"}, {"ok", "open"}, {"del", "erase"}, {"`", "back"}};
  }

  void key(const KeyEvent& e) override {
    if (move(e, int(results_.size()))) return;
    if (e.key == Key::Back) {
      app.pop();
    } else if (e.key == Key::Ok) {
      if (selected_ >= int(results_.size())) return;
      const Result& r = results_[selected_];
      if (r.pack >= 0) openPack(app, r.pack);
      else openFlagByImage(app, r.flag);
    } else if (field_.key(e)) {
      search();
    }
  }

 private:
  struct Result {
    int pack, flag;
  };

  void search() {
    results_.clear();
    selected_ = first_ = 0;
    std::string needle = fold(field_.text);
    while (!needle.empty() && needle.back() == ' ') needle.pop_back();
    while (!needle.empty() && needle.front() == ' ') needle.erase(0, 1);
    if (needle.empty()) return;
    for (int i = 0; i < app.sd.packCount() && results_.size() < 8; i++) {
      const PackInfo& pack = app.sd.pack(i);
      if (fold(pack.title).find(needle) != std::string::npos || fold(pack.subtitle).find(needle) != std::string::npos)
        results_.push_back({i, -1});
    }
    int flags = 0;
    app.sd.search([&](const char* text, int flag) {
      if (std::string(text).find(needle) != std::string::npos) {
        results_.push_back({-1, flag});
        flags++;
      }
      return flags < 20;
    });
  }

  TextField field_;
  std::vector<Result> results_;
};

void LearnScreen::key(const KeyEvent& e) {
  if (move(e, int(categories_.size()))) return;
  if (e.key == Key::Ok && !categories_.empty()) app.open<CategoryScreen>(categories_[selected_]);
  else if (e.key == Key::Char && e.ch == '/') app.open<SearchScreen>();
}

// ---- A pack ----

class PackScreen : public Screen {
 public:
  PackScreen(App& app, int pack) : Screen(app), pack_(pack), info_(app.sd.pack(pack)) {
    resume();
  }

  void resume() override {
    if (data_.places.empty()) data_ = app.sd.loadList(pack_);
    records_ = app.store.records(info_.id);
  }

  void cover() override {
    data_ = PackList();
    records_.clear();
  }

  bool smallKeys() const override { return true; }

  Status status() override {
    const int familiar = app.store.familiar(info_.id);
    return {info_.title, std::to_string(info_.count ? int(jsRound(100.0 * familiar / info_.count)) : 0) + "% learned",
            std::to_string(familiar) + " of " + std::to_string(info_.count), -1};
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    const int tag = drawLevelTag(app, levelForScore(std::max(0.0, info_.niche)), 315, 1);
    const int room = 315 - tag - 12;
    const Font& heading = c.width(F19B, info_.title) <= room ? F19B : c.width(F17B, info_.title) <= room ? F17B : F15B;
    c.textFit(heading, info_.title, 5, 18, app.colors.text, room);

    int counts[4] = {0, 0, 0, 0};
    for (const auto& region : data_.places)
      if (region.quizzable) counts[int(mastery(region))]++;
    // The four counts on one line, each chip as wide as its words need.
    std::string labels[4];
    int spare = 312 - 3 * 3;
    // Larger text doesn't go into these four unless it leaves room between them.
    const bool large = c.largeText;
    if (large) {
      int need = 4 * 10;
      for (int i = 0; i < 4; i++) need += c.width(F13, std::to_string(counts[i]) + " " + masteryTitle(Mastery(i)));
      if (need > spare) c.largeText = false;
    }
    for (int i = 0; i < 4; i++) {
      labels[i] = std::to_string(counts[i]) + " " + masteryTitle(Mastery(i));
      spare -= c.width(F13, labels[i]);
    }
    for (int i = 0, x = 4; i < 4; i++) {
      const int w = c.width(F13, labels[i]) + (spare + i) / 4;
      const bool mastered = i == 3;
      if (mastered) c.round(x, 24, w, 18, 6, app.colors.tint);
      else c.card(x, 24, w, 18, 6, app.colors.card, app.colors.separator);
      c.text(F13, labels[i], x + w / 2, 37, mastered ? app.colors.onTint : app.colors.text, Align::Center);
      x += w + 3;
    }
    c.largeText = large;
    const int asked = counts[0] + counts[1] + counts[2] + counts[3];
    drawProgress(app, 4, 43, 312, 2, asked ? float(counts[2] + counts[3]) / asked : 0, app.colors.tint, app.colors.card);

    // Names under the flags, four across and as many rows as fit above the keys.
    const int count = int(data_.byName.size()), rows = std::max(1, (app.bottom() - kGridTop) / kRowHigh);
    const int lines = (count + kAcross - 1) / kAcross;
    first_ = scrollFor(focus_ < 0 ? 0 : focus_ / kAcross, first_, rows, lines);
    for (int i = first_ * kAcross; i < count && i < (first_ + rows) * kAcross; i++) {
      const ListPlace& region = data_.places[data_.byName[i]];
      const int centre = 40 + (i % kAcross) * 78, y = kGridTop + (i / kAcross - first_) * kRowHigh;
      const bool on = i == focus_;
      if (on) c.round(centre - 39, y, 78, kRowHigh - 1, 7, app.colors.tint);
      if (region.flag >= 0) app.drawFlag(region.flag, centre - 28, y + 3, 56, 37);
      else c.card(centre - 28, y + 3, 56, 37, 3, app.colors.specimen, app.colors.separator);
      const Mastery m = mastery(region);
      if (m != Mastery::New) {
        const uint16_t dot[] = {0, kGrey500, kWhite, kOr};
        c.round(centre + 21, y + 32, 11, 11, 5, kSable);
        c.round(centre + 23, y + 34, 7, 7, 3, dot[int(m)]);
      }
      c.textFit(F13, region.name, centre, y + 53, on ? app.colors.onTint : app.colors.text, 76, Align::Center);
    }
    drawScrollMarks(app, first_, rows, lines, kGridTop + 2, app.bottom() - 3);
  }

  std::vector<Hint> hints() override {
    const char* ok = focus_ >= 0 ? "open" : isUnlocked(info_) ? "learn" : "locked";
    return {{"; . , /", "move"}, {"ok", ok}, {"R", "reset"}, {"`", "back"}};
  }

  void key(const KeyEvent& e) override {
    const int count = int(data_.byName.size());
    switch (e.key) {
      case Key::Back:
        if (focus_ >= 0) focus_ = -1;
        else app.pop();
        break;
      case Key::Right:
        if (count) focus_ = (focus_ + 1) % count;
        break;
      case Key::Left:
        if (count) focus_ = focus_ <= 0 ? count - 1 : focus_ - 1;
        break;
      case Key::Down:
        if (count) focus_ = focus_ < 0 ? 0 : std::min(count - 1, focus_ + kAcross);
        break;
      case Key::Up:
        focus_ = focus_ < kAcross ? -1 : focus_ - kAcross;
        break;
      case Key::Ok:
        if (focus_ >= 0) openFlag(app, pack_, data_.byName[focus_]);
        else if (isUnlocked(info_)) openQuizSetup(app, pack_);
        else app.toast(std::string("Unlock ") + tierName(info_.tier) + " on your phone. Pairing comes later.");
        break;
      case Key::Char:
        if (e.ch == 'r') {
          openConfirm(app, "Reset progress for " + info_.title + "?", "Your favourites are kept.",
                      [&app = app, id = info_.id] { app.store.resetPack(id); });
        }
        break;
      default:
        break;
    }
  }

 private:
  static constexpr int kAcross = 4, kGridTop = 46, kRowHigh = 57;

  Mastery mastery(const ListPlace& region) const {
    auto found = records_.find(region.id);
    return found == records_.end() ? Mastery::New : masteryOf(found->second.state);
  }

  int pack_;
  PackInfo info_;
  PackList data_;
  Records records_;
  int focus_ = -1, first_ = 0;
};

// ---- A flag's page ----

class FlagScreen : public Screen {
 public:
  FlagScreen(App& app, int pack, int regionIndex) : Screen(app), pack_(pack), regionIndex_(regionIndex) {
    app.sd.region(pack, regionIndex, region_);
    info_ = app.flag(region_.flag);
    resume();
  }

  void resume() override {
    seen_ = app.store.record(app.sd.pack(pack_).id, region_.id, record_);
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    const PackInfo& pack = app.sd.pack(pack_);
    drawCross(app, 6, 9, app.colors.text);
    if (region_.rank > 0) c.text(F17B, flagNumber(region_.rank), 20, 20, app.colors.text);
    drawLevelTag(app, region_.niche >= 0 ? levelForScore(region_.niche) : 0, 314, 5);
    if (region_.flag >= 0) drawFieldCard(app, region_.flag, 6, 36, 134, 142, 120, 92);
    else c.round(6, 36, 134, 142, 9, app.colors.specimen);
    int lines = 1;
    const int below = drawName(c, lines);
    if (page_ == 0) drawFacts(c, pack, below, lines);
    else drawDetails(c, below);
  }

  std::vector<Hint> hints() override {
    if (app.sd.pack(pack_).hasMap) return {{"F", "fav"}, {"S", "save"}, {"M", "map"}, {"; .", "more"}, {"`", "back"}};
    return {{"F", "favourite"}, {"S", "save"}, {"; .", "more"}, {"`", "back"}};
  }

  Status status() override { return {region_.name, "", app.sd.pack(pack_).title, -1}; }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) {
      if (page_) page_ = 0;
      else app.pop();
    } else if (e.key == Key::Down) {
      page_ = std::min(page_ + 1, std::max(1, pages_));
    } else if (e.key == Key::Up) {
      page_ = std::max(0, page_ - 1);
    } else if (e.key == Key::Char && e.ch == 'f' && region_.flag >= 0) {
      app.store.toggleFavourite(pack_, region_);
    } else if (e.key == Key::Char && e.ch == 's') {
      app.savePicture(region_.name, region_.flag);
    } else if (e.key == Key::Char && e.ch == 'm' && app.sd.pack(pack_).hasMap) {
      openMap(app, pack_, regionIndex_, region_.name);
    }
  }

 private:
  static constexpr int kColumn = 148, kRoom = 166;
  // The lines of f/<pack>.bin's text for a place.
  enum Fact { kCapital, kAdopted, kPopulation, kArea, kLocal, kMeaning, kArticle, kFacts };

  /** What fetch_facts.py found about this place, if anything. */
  // Only asked for once "more" is pressed: reading them takes too long to do for every flag opened.
  void loadFacts() {
    if (factsRead_) return;
    factsRead_ = true;
    const std::string file = "f/" + std::to_string(pack_) + ".bin";
    uint8_t header[12], record[8];
    if (!app.sd.read(file, 0, header, sizeof(header)) || std::memcmp(header, "FHFC", 4)) return;
    auto word = [](const uint8_t* p) {
      return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    };
    if (uint32_t(regionIndex_) >= word(header + 8) ||
        !app.sd.read(file, 12 + uint32_t(regionIndex_) * 8, record, sizeof(record)))
      return;
    const uint32_t length = word(record + 4);
    if (!length || length > 4096) return;
    std::string text(length, '\0');
    if (!app.sd.read(file, word(record), &text[0], length)) return;
    size_t from = 0;
    for (int i = 0; i < kFacts; i++) {
      const size_t to = text.find('\n', from);
      facts_[i] = text.substr(from, to == std::string::npos ? to : to - from);
      if (to == std::string::npos) break;
      from = to + 1;
    }
  }

  /** The name, in up to three lines. Returns the last baseline and counts the lines. */
  int drawName(Canvas& c, int& count) {
    const std::string& name = region_.name;
    if (c.width(F22, name) <= kRoom) {
      c.text(F22, name, kColumn, 52, app.colors.text);
      count = 1;
      return 54;
    }
    auto lines = c.wrap(F19B, name, kRoom);
    const Font& font = lines.size() <= 2 ? F19B : F15B;
    if (lines.size() > 2) lines = c.wrap(F15B, name, kRoom);
    count = std::min(3, int(lines.size()));
    const int step = font.cap + 8;
    for (int i = 0; i < count; i++) {
      std::string line = lines[i];
      if (i == 2 && lines.size() > 3) line += " " + lines[3];
      c.textFit(font, line, kColumn, 54 + i * step, app.colors.text, kRoom);
    }
    return 54 + (count - 1) * step;
  }

  void drawFacts(Canvas& c, const PackInfo& pack, int y, int nameLines) {
    if (nameLines == 1) {
      std::string kind = pack.kind + (pack.country.empty() ? "" : " · " + pack.country);
      c.textFit(F14B, kind, kColumn, y + 19, app.colors.text2, kRoom);
      y += 19;
    }
    const char* labels[] = {"Depth", "Ratio", "Rank"};
    const std::string values[] = {region_.niche >= 0 ? std::to_string(int(jsRound(region_.niche))) : "-",
                                  info_.ratio.empty() ? "-" : info_.ratio,
                                  region_.rank > 0 ? "#" + formatCount(region_.rank) : "-"};
    const int columns[] = {kColumn, kColumn + 60, kColumn + 114}, widths[] = {56, 50, 52};
    for (int i = 0; i < 3; i++) {
      c.text(F14, labels[i], columns[i], y + 20, app.colors.text2);
      c.textFit(F19B, values[i], columns[i], y + 43, app.colors.text, widths[i]);
    }
    y += 52;
    if (region_.flag < 0) {
      c.text(F14, "This place has no flag.", kColumn, y + 16, app.colors.text2);
      return;
    }
    // The colour chips, if there's room for them above the favourite button.
    if (y + 29 + 26 <= app.bottom() - 2) {
      int x = kColumn;
      for (size_t i = 0; i < info_.tinctures.size(); i++) {
        const int t = info_.tinctures[i];
        if (t >= int(app.tinctures().size())) continue;
        const int w = c.width(F14B, app.tinctures()[t].name) + 29;
        const bool last = i + 1 == info_.tinctures.size();
        if (x + w > (last ? 316 : 290)) {
          const std::string more = "+" + std::to_string(info_.tinctures.size() - i);
          c.round(x, y, c.width(F14B, more) + 14, 25, 12, app.colors.card);
          c.text(F14B, more, x + 7, y + 17, app.colors.text);
          break;
        }
        c.round(x, y, w, 25, 12, app.colors.card);
        c.fill(x + 9, y + 7, 11, 11, kGrey500);
        c.fill(x + 10, y + 8, 9, 9, rgb(app.tinctures()[t].color));
        c.text(F14B, app.tinctures()[t].name, x + 23, y + 17, app.colors.text);
        x += w + 4;
      }
      y += 29;
    }
    const bool favourite = app.store.isFavourite(app.sd.pack(pack_).id, region_.id);
    const std::string label = favourite ? "Favourite" : "Add favourite";
    const uint16_t text = favourite ? app.colors.onTint : app.colors.text;
    c.round(kColumn, y, c.width(F14B, label) + 40, 26, 13, favourite ? app.colors.tint : app.colors.card);
    drawHeart(app, kColumn + 10, y + 8, favourite, text);
    c.text(F14B, label, kColumn + 29, y + 18, text);
  }

  void drawDetails(Canvas& c, int y) {
    loadFacts();
    // Everything else the phone's page shows, flowed into pages of lines.
    std::vector<std::pair<std::string, bool>> lines;  // text, heading
    auto add = [&](const std::string& heading, const std::string& body) {
      if (body.empty()) return;
      lines.push_back({heading, true});
      for (const auto& l : c.wrap(F15B, body, kRoom - 6)) lines.push_back({l, false});
    };
    add("Local name", region_.localName.empty() ? facts_[kLocal] : region_.localName);
    add("Capital", facts_[kCapital]);
    add("Flag adopted", facts_[kAdopted]);
    add("Population", facts_[kPopulation]);
    add("Area", facts_[kArea]);
    std::string aliases;
    for (size_t i = 0; i < region_.aliases.size() && i < 4; i++) aliases += (i ? ", " : "") + region_.aliases[i];
    add("Also known as", aliases);
    add("Note", region_.note);
    if (region_.rank > 0)
      add("Nicheness", std::to_string(region_.rank) + "/" + std::to_string(app.sd.rankedCount()));
    if (region_.quizzable) {
      add("Your progress", seen_ ? masteryTitle(masteryOf(record_.state)) : "New");
      if (seen_ && record_.state.lastReviewed >= 0) {
        // With no clock set, each time the Cardputer is switched on counts as a day.
        const bool real = app.platform.clockSet();
        int64_t days = (record_.state.due - app.platform.now() + kDayMs - 1) / kDayMs;
        add("Next review", days <= 0 ? "Now" : days == 1 ? (real ? "Tomorrow" : "Next time") :
                               "In " + std::to_string(int(days)) + (real ? " days" : " visits"));
      }
      if (seen_ && masteryOf(record_.state) == Mastery::Familiar && !record_.state.typed)
        add("To master it", "Type its name in Type the Name.");
    }
    add("Pack", app.sd.pack(pack_).title);
    const int perPage = std::max(3, (app.bottom() - 6 - (y + 19)) / 19 + 1);
    for (size_t i = perPage - 1; i < lines.size(); i += perPage)
      if (lines[i].second) lines.insert(lines.begin() + i, {"", false});
    const int narrow = std::max(1, int(lines.size() + perPage - 1) / perPage);
    // What the flag means reads across the whole width, on pages after these.
    std::vector<std::pair<std::string, bool>> wide;  // text, the source line
    if (!facts_[kMeaning].empty()) {
      for (const auto& l : c.wrap(F15B, facts_[kMeaning], kWidth - 20)) wide.push_back({l, false});
      for (const auto& l : c.wrap(F14, "Wikipedia, " + facts_[kArticle] + " (CC BY-SA)", kWidth - 20))
        wide.push_back({l, true});
    }
    const int perWide = std::max(3, (app.bottom() - 6 - 70) / 19 + 1);
    pages_ = narrow + int(wide.size() + perWide - 1) / perWide;
    page_ = std::min(page_, pages_);
    if (page_ > narrow) {
      c.fill(0, 30, kWidth, app.bottom() - 30, app.colors.background);
      c.textFit(F19B, region_.name, 10, 46, app.colors.text, kWidth - 24);
      const int from = (page_ - narrow - 1) * perWide;
      for (int row = 0; row < perWide && from + row < int(wide.size()); row++) {
        const auto& line = wide[from + row];
        c.textFit(line.second ? F14 : F15B, line.first, 10, 70 + row * 19,
                  line.second ? app.colors.text2 : app.colors.text, kWidth - 20);
      }
      drawScrollMarks(app, page_ - 1, 1, pages_, 70, app.bottom() - 6);
      return;
    }
    const int at = (page_ - 1) * perPage;
    for (int row = 0; row < perPage && at + row < int(lines.size()); row++) {
      const auto& line = lines[at + row];
      c.textFit(line.second ? F14B : F15B, line.first, kColumn, y + 19 + row * 19,
                line.second ? app.colors.text3 : app.colors.text, kRoom - 4);
    }
    drawScrollMarks(app, page_ - 1, 1, pages_, 70, app.bottom() - 6);
  }

  int pack_, regionIndex_;
  std::string facts_[kFacts];
  Region region_;
  FlagInfo info_;
  Record record_;
  bool seen_ = false, factsRead_ = false;
  int page_ = 0, pages_ = 1;
};

// ---- Where a place is ----

class MapScreen : public Screen {
 public:
  MapScreen(App& app, int pack, int region, std::string name)
      : Screen(app), region_(region), name_(std::move(name)), map_(app, 0, 0, kWidth, kHeight) {
    app.dropPictures();  // the map's picture needs the room
    app.show();
    loaded_ = map_.load(pack) && map_.ready();
    if (loaded_) {
      map_.setView(0, app.bottom() < kHeight ? app.bottom() : kHeight);
      map_.focus(region_);
    }
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    if (!loaded_) {
      c.text(F19B, "No map for this place", kWidth / 2, 110, app.colors.text, Align::Center);
      return;
    }
    map_.setView(0, app.bottom());
    // The place in a strong colour, every other in the colour of land.
    const bool classic = app.store.settings.accent == 0;
    const uint16_t land = app.store.settings.dark ? rgb(0x4A5560) : rgb(0xFFFFFF);
    std::vector<uint16_t> fill(size_t(map_.places()), land);
    if (region_ < int(fill.size())) fill[region_] = classic ? rgb(0xF00018) : app.colors.tint;
    map_.draw(fill);
    const int w = std::min(c.width(F17B, name_), kWidth - 28);
    c.round(4, 4, w + 16, 27, 8, kSable);
    c.textFit(F17B, name_, 12, 23, kPaper, w);
  }

  std::vector<Hint> hints() override {
    return {{"; . , /", "move"}, {"- =", "zoom"}, {"ok", whole_ ? "close up" : "wider"}, {"`", "back"}};
  }

  Status status() override { return {name_, "Map", "", -1}; }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) app.pop();
    if (!loaded_) return;
    if (e.key == Key::Up) map_.pan(0, -1);
    else if (e.key == Key::Down) map_.pan(0, 1);
    else if (e.key == Key::Left) map_.pan(-1, 0);
    else if (e.key == Key::Right) map_.pan(1, 0);
    else if (e.key == Key::Char && (e.ch == '=' || e.ch == '+')) map_.zoom(1.6f);
    else if (e.key == Key::Char && (e.ch == '-' || e.ch == '_')) map_.zoom(1 / 1.6f);
    else if (e.key == Key::Ok) {
      whole_ = !whole_;
      if (whole_) map_.reset();
      else map_.focus(region_);
    }
  }

 private:
  int region_;
  std::string name_;
  PackMap map_;
  bool loaded_ = false, whole_ = false;
};

class ConfirmScreen : public Screen {
 public:
  ConfirmScreen(App& app, std::string title, std::string body, std::function<void()> action)
      : Screen(app), title_(std::move(title)), body_(std::move(body)), action_(std::move(action)) {}

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    const auto title = c.wrap(F22, title_, 290);
    int y = 85 - (int(title.size()) - 2) * 13;
    for (const auto& line : title) c.text(F22, line, 160, y, app.colors.text, Align::Center), y += 26;
    y += 7;
    for (const auto& line : c.wrap(F17B, body_, 290)) c.text(F17B, line, 160, y, app.colors.text2, Align::Center), y += 22;
  }

  std::vector<Hint> hints() override { return {{"ok", "yes, reset"}, {"`", "cancel"}}; }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Ok) {
      action_();
      app.pop();
    } else if (e.key == Key::Back) {
      app.pop();
    }
  }

 private:
  std::string title_, body_;
  std::function<void()> action_;
};

}  // namespace

std::unique_ptr<Screen> makeLearnTab(App& app) { return std::unique_ptr<Screen>(new LearnScreen(app)); }
void openPack(App& app, int pack) { app.open<PackScreen>(pack); }
void openFlag(App& app, int pack, int region) { app.open<FlagScreen>(pack, region); }
void openMap(App& app, int pack, int region, const std::string& name) { app.open<MapScreen>(pack, region, name); }

void openFlagByImage(App& app, int flag) {
  const FlagInfo info = app.flag(flag);
  if (info.homePack >= 0) {
    openFlag(app, info.homePack, info.homeRegion);
    return;
  }
  // A pack's country flag that isn't itself collectable: nothing more to show.
  app.toast(info.name);
}

void openConfirm(App& app, const std::string& title, const std::string& body, std::function<void()> action) {
  app.open<ConfirmScreen>(title, body, std::move(action));
}

}  // namespace fh

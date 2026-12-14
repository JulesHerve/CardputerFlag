// Learn: categories, search, a pack and a flag's page.
#include <algorithm>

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
  c.card(x, y, w, h, 5, app.colors.card, app.colors.text);
  std::string shown = secret ? std::string(text.size(), '*') : text;
  int baseline = y + (h + F9B.cap + 1) / 2;
  if (shown.empty()) {
    c.fill(x + 6, baseline - F9B.cap - 1, 1, F9B.cap + 3, app.colors.text);
    c.textFit(F7, placeholder, x + 9, baseline - 1, app.colors.text3, w - 14);
    return;
  }
  // The end of the text stays visible.
  while (c.width(F9B, shown) > w - 16 && !shown.empty()) shown.erase(0, 1);
  int width = c.text(F9B, shown, x + 7, baseline, app.colors.text);
  c.fill(x + 8 + width, baseline - F9B.cap - 1, 1, F9B.cap + 3, app.colors.text);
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
    drawTitle(app, "Learn");
    int w = pillWidth(app, "/ Search");
    drawPill(app, 233 - w, 4, "/ Search", false);
    const int visible = 5, count = int(categories_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 17;
      const Category& category = categories_[i];
      bool on = i == selected_;
      uint16_t text = on ? app.colors.onTint : app.colors.text;
      if (on) c.round(6, y, 228, 16, 4, app.colors.tint);
      else c.fill(10, y + 16, 220, 1, app.colors.separator);
      for (int k = 0; k < 2 && k < int(category.flags.size()); k++) app.drawFlag(category.flags[k], 10 + k * 16, y + 3, 15, 10);
      c.textFit(F9B, category.title, 44, y + 13, text, 210 - 44 - c.width(F7, std::to_string(category.packs.size())));
      int cw = c.width(F7, std::to_string(category.packs.size()));
      c.text(F7, std::to_string(category.packs.size()), 223 - cw, y + 12, on ? app.colors.onTint : app.colors.text2);
      c.line(226, y + 5, 228, y + 8, app.colors.text2);
      c.line(228, y + 8, 226, y + 11, app.colors.text2);
      if (learned_[i] > 0) c.fill(44, y + 15, std::max(2, int(160 * learned_[i])), 1, on ? app.colors.onTint : app.colors.tint);
    }
    drawScrollMarks(app, first_, visible, count, 20, 103);
    drawHints(app, {{"; .", "move"}, {"ok", "open"}, {"2", "favourites"}, {"0", "settings"}});
  }

  Guide guide() override {
    return {"Learn", {{"; .", "choose"}, {"ok", "open"}, {"/", "search"}, {"0", "settings"}}};
  }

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
    std::string summary = countLabel(int(category_.packs.size()), "pack") + " · " +
                          std::to_string(total ? int(jsRound(100.0 * known / total)) : 0) + "% learned";
    int right = c.text(F6, summary, 233, 13, app.colors.text2, Align::Right);
    c.textFit(F11B, category_.title, 7, 14, app.colors.text, 222 - right);
    const int visible = 4, count = int(category_.packs.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 24;
      const PackInfo& pack = app.sd.pack(category_.packs[i]);
      bool on = i == selected_;
      uint16_t text = on ? app.colors.onTint : app.colors.text, soft = on ? app.colors.onTint : app.colors.text2;
      if (on) c.round(6, y, 228, 23, 4, app.colors.tint);
      else c.fill(10, y + 23, 220, 1, app.colors.separator);
      if (pack.countryFlag >= 0) app.drawFlag(pack.countryFlag, 10, y + 4, 21, 14);
      else c.round(12, y + 6, 17, 10, 2, app.colors.fill);
      c.textFit(F9B, pack.title, 36, y + 13, text, 160);
      float share = pack.count ? float(app.store.familiar(pack.id)) / pack.count : 0;
      c.fill(36, y + 18, 120, 2, on ? app.colors.card : app.colors.fill);
      if (share > 0) c.fill(36, y + 18, std::max(2, int(120 * share)), 2, on ? app.colors.onTint : app.colors.tint);
      int x = 228;
      if (isUnlocked(pack)) c.text(F7, std::to_string(pack.count), x, y + 14, soft, Align::Right);
      else drawLock(app, x - 6, y + 6, soft);
      // Nicheness: the pack's level on the five-dash meter.
      drawLadder(app, 162, y + 18, levelForScore(std::max(0.0, pack.niche)), 4, text, on ? app.colors.card : app.colors.fill);
    }
    drawScrollMarks(app, first_, visible, count, 20, 112);
    drawHints(app, {{";", "up"}, {".", "down"}, {"ok", "open"}, {"`", "back"}});
  }

  Guide guide() override { return {"Packs", {{"; .", "choose"}, {"ok", "open"}, {"`", "back"}}}; }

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
    drawField(app, field_.text, "Search flags and packs", 6, 3, 228, 17);
    const int visible = 5, count = int(results_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 23 + row * 18;
      const Result& r = results_[i];
      bool on = i == selected_;
      uint16_t text = on ? app.colors.onTint : app.colors.text;
      if (on) c.round(6, y, 228, 17, 4, app.colors.tint);
      if (r.pack >= 0) {
        const PackInfo& pack = app.sd.pack(r.pack);
        if (pack.countryFlag >= 0) app.drawFlag(pack.countryFlag, 10, y + 2, 21, 13);
        else c.round(12, y + 4, 17, 9, 2, app.colors.fill);
        c.textFit(F9B, pack.title, 36, y + 12, text, 160);
        c.text(F6, "pack", 229, y + 12, on ? app.colors.onTint : app.colors.text2, Align::Right);
      } else {
        app.drawFlag(r.flag, 10, y + 2, 21, 13);
        c.textFit(F9B, app.flag(r.flag).name, 36, y + 12, text, 188);
      }
    }
    if (results_.empty())
      c.text(F7, field_.text.empty() ? "Type a flag, a place or a pack" : "Nothing found", kWidth / 2, 60,
             app.colors.text2, Align::Center);
    drawScrollMarks(app, first_, visible, count, 23, 112);
    drawHints(app, {{"; .", "move"}, {"ok", "open"}, {"`", "back"}});
  }

  Guide guide() override {
    return {"Search", {{"a-z", "type"}, {"; .", "choose"}, {"ok", "open"}, {"del", "erase"}, {"`", "back"}}};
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
    sortOrder();
  }

  void cover() override {
    data_ = PackList();
    records_.clear();
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int tag = drawLevelTag(app, levelForScore(std::max(0.0, info_.niche)), 233, 3);
    drawTitle(app, info_.title, 222 - tag);

    int counts[4] = {0, 0, 0, 0};
    for (const auto& region : data_.places)
      if (region.quizzable) counts[int(mastery(region))]++;
    for (int i = 0; i < 4; i++) {
      int x = 6 + i * 58;
      bool mastered = i == 3;
      if (mastered) c.round(x, 19, 54, 29, 5, app.colors.tint);
      else c.card(x, 19, 54, 29, 5, app.colors.card, app.colors.separator);
      uint16_t text = mastered ? app.colors.onTint : app.colors.text;
      c.text(F9B, std::to_string(counts[i]), x + 27, 32, text, Align::Center);
      c.text(F6, masteryTitle(Mastery(i)), x + 27, 44, mastered ? app.colors.onTint : app.colors.text2, Align::Center);
    }

    const int count = int(order_.size());
    int page = focus_ < 0 ? 0 : focus_ / kAcross * kAcross;
    for (int k = 0; k < kAcross && page + k < count; k++) {
      const ListPlace& region = data_.places[order_[page + k]];
      int x = 9 + k * 58;
      if (page + k == focus_) c.round(x - 5, 49, 58, 43, 4, app.colors.tint);
      if (region.flag >= 0) app.drawFlag(region.flag, x + 2, 51, 44, 27);
      else c.card(x + 2, 51, 44, 27, 2, app.colors.fill, app.colors.separator);
      Mastery m = mastery(region);
      if (m != Mastery::New) {
        const uint16_t dot[] = {0, kGrey500, kWhite, kOr};
        c.round(x + 41, 73, 7, 7, 3, kSable);
        c.round(x + 42, 74, 5, 5, 2, dot[int(m)]);
      }
      c.textFit(F6, region.name, x + 24, 89, page + k == focus_ ? app.colors.onTint : app.colors.text, 56, Align::Center);
    }

    bool unlocked = isUnlocked(info_);
    int x = 6;
    if (unlocked) {
      int w = pillWidth(app, "ok Learn", F7B) + 9;
      c.round(x, 93, w, 15, 7, focus_ < 0 ? app.colors.tint : app.colors.card);
      uint16_t text = focus_ < 0 ? app.colors.onTint : app.colors.text;
      drawPlay(app, x + 7, 96, text);
      c.text(F7B, "ok Learn", x + 15, 104, text);
      x += w + 4;
    } else {
      int w = pillWidth(app, "Locked", F7B) + 9;
      c.round(x, 93, w, 15, 7, app.colors.fill);
      drawLock(app, x + 6, 96, app.colors.text2);
      c.text(F7B, "Locked", x + 15, 104, app.colors.text2);
      x += w + 4;
    }
    static const char* const sorts[] = {"name", "depth", "progress"};
    x += drawPill(app, x, 93, std::string("O ") + sorts[sort_] + (reversed_ ? " ^" : ""), false) + 4;
    drawPill(app, x, 93, "R Reset", false, F7B, 15, 6);

    c.textFit(F6, status(), 7, 116, app.colors.text2, 226);
    drawHints(app, {{", /", "move"}, {"ok", focus_ >= 0 ? "open" : isUnlocked(info_) ? "learn" : "locked"}, {"I", "invert"}, {"`", "back"}});
  }

  Guide guide() override {
    const char* ok = focus_ >= 0 ? "open" : isUnlocked(info_) ? "learn" : "locked";
    return {"Pack",
            {{", /", "flag"}, {"; .", "row"}, {"ok", ok}, {"O", "sort"}, {"I", "reverse"}, {"R", "reset"}, {"`", "back"}}};
  }

  void key(const KeyEvent& e) override {
    const int count = int(order_.size());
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
        if (focus_ >= 0) openFlag(app, pack_, order_[focus_]);
        else if (isUnlocked(info_)) openQuizSetup(app, pack_);
        else app.toast(std::string("Unlock ") + tierName(info_.tier) + " on your phone. Pairing comes later.");
        break;
      case Key::Char:
        if (e.ch == 'o') {
          sort_ = (sort_ + 1) % 3;
          sortOrder();
        } else if (e.ch == 'i') {
          reversed_ = !reversed_;
          sortOrder();
        } else if (e.ch == 'r') {
          openConfirm(app, "Reset progress for " + info_.title + "?", "Your favourites are kept.",
                      [&app = app, id = info_.id] { app.store.resetPack(id); });
        }
        break;
      default:
        break;
    }
  }

 private:
  static constexpr int kAcross = 4;

  Mastery mastery(const ListPlace& region) const {
    auto found = records_.find(region.id);
    return found == records_.end() ? Mastery::New : masteryOf(found->second.state);
  }

  void sortOrder() {
    order_.clear();
    const auto& base = sort_ == 1 ? data_.byNiche : data_.byName;
    order_.assign(base.begin(), base.end());
    if (sort_ == 2)
      std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) {
        return int(mastery(data_.places[a])) < int(mastery(data_.places[b]));
      });
    if (reversed_) std::reverse(order_.begin(), order_.end());
  }

  std::string status() {
    if (!isUnlocked(info_))
      return std::string("Browse for free. Unlock ") + tierName(info_.tier) + " on your phone to study this pack.";
    std::string out;
    if (!app.platform.clockSet()) return info_.subtitle;
    int64_t now = app.platform.now();
    int fresh = 0, due = 0;
    for (const auto& region : data_.places) {
      if (!region.quizzable) continue;
      auto found = records_.find(region.id);
      if (found == records_.end() || found->second.state.lastReviewed < 0) fresh++;
      else if (found->second.state.due <= now) due++;
    }
    if (due && fresh) out = std::to_string(due) + " due · " + std::to_string(fresh) + " new";
    else if (due) out = std::to_string(due) + " due for review";
    else if (fresh) out = std::to_string(fresh) + " new";
    else out = "All caught up.";
    if (!info_.subtitle.empty()) out += " · " + info_.subtitle;
    return out;
  }

  int pack_;
  PackInfo info_;
  PackList data_;
  Records records_;
  std::vector<int> order_;
  int sort_ = 0, focus_ = -1;
  bool reversed_ = false;
};

// ---- A flag's page ----

class GridScreen : public ListScreen {
 public:
  GridScreen(App& app, std::string title, std::vector<int> flags) : ListScreen(app), title_(std::move(title)), flags_(std::move(flags)) {}

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, title_);
    for (int i = 0; i < int(flags_.size()) && i < 4; i++) {
      int x = 6 + (i % 2) * 116, y = 19 + (i / 2) * 48;
      bool on = i == selected_;
      c.round(x, y, 112, 46, 5, on ? app.colors.tint : app.colors.card);
      app.drawFlag(flags_[i], x + 24, y + 3, 64, 30);
      c.textFit(F7B, app.flag(flags_[i]).name, x + 56, y + 42, on ? app.colors.onTint : app.colors.text, 106, Align::Center);
    }
    drawHints(app, {{"; . , /", "move"}, {"ok", "open"}, {"`", "back"}});
  }

  Guide guide() override { return {"Lookalikes", {{"; . , /", "move"}, {"ok", "open"}, {"`", "back"}}}; }

  void key(const KeyEvent& e) override {
    int n = std::min(4, int(flags_.size()));
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && n) openFlagByImage(app, flags_[selected_]);
    else if (n && (e.key == Key::Left || e.key == Key::Right)) selected_ = (selected_ ^ 1) < n ? selected_ ^ 1 : selected_;
    else if (n && (e.key == Key::Up || e.key == Key::Down)) selected_ = (selected_ + 2) < n ? selected_ + 2 : selected_ % 2;
  }

 private:
  std::string title_;
  std::vector<int> flags_;
};

class PackListScreen : public ListScreen {
 public:
  PackListScreen(App& app, std::vector<int> packs) : ListScreen(app), packs_(std::move(packs)) {}

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "In these packs");
    const int visible = 5, count = int(packs_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 19;
      bool on = i == selected_;
      if (on) c.round(6, y, 228, 18, 4, app.colors.tint);
      c.textFit(F9B, app.sd.pack(packs_[i]).title, 12, y + 12, on ? app.colors.onTint : app.colors.text, 214);
    }
    drawScrollMarks(app, first_, visible, count, 20, 112);
    drawHints(app, {{";", "up"}, {".", "down"}, {"ok", "open"}, {"`", "back"}});
  }

  Guide guide() override { return {"Its packs", {{"; .", "choose"}, {"ok", "open"}, {"`", "back"}}}; }

  void key(const KeyEvent& e) override {
    if (move(e, int(packs_.size()))) return;
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && !packs_.empty()) openPack(app, packs_[selected_]);
  }

 private:
  std::vector<int> packs_;
};

class FlagScreen : public Screen {
 public:
  FlagScreen(App& app, int pack, int regionIndex) : Screen(app), pack_(pack) {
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
    drawClose(app, region_.rank > 0 ? flagNumber(region_.rank) : "");
    int level = region_.niche >= 0 ? levelForScore(region_.niche) : 0;
    drawLevelTag(app, level, 233, 3);
    if (region_.flag >= 0) drawFieldCard(app, region_.flag, 6, 18, 105, 92, 94, 68);
    else c.round(6, 18, 105, 92, 5, app.colors.specimen);
    const int x = 117, width = 120;
    int y = 32 + std::min(14, drawFlagName(app, region_.name, x, 19, width, app.colors.text) - 16);
    if (page_ == 0) drawFacts(c, pack, x, y, width);
    else drawDetails(c, x, y, width);
    if (page_ == 0) drawHints(app, {{"F", "favourite"}, {"L", "lookalikes"}, {"P", "packs"}, {"S", "share"}});
    else {
      const std::string at = "more " + std::to_string(page_) + "/" + std::to_string(pages_);
      drawHints(app, {{";", "up"}, {".", at.c_str()}, {"F", "favourite"}, {"`", "back"}});
    }
  }

  Guide guide() override {
    return {"Flag",
            {{"F", "favourite"}, {"L", "alikes"}, {"P", "packs"}, {"S", "share"}, {"; .", "more"}, {"`", "back"}}};
  }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) {
      if (page_) page_ = 0;
      else app.pop();
    } else if (e.key == Key::Down) {
      page_ = std::min(page_ + 1, std::max(1, pages_));
    } else if (e.key == Key::Up) {
      page_ = std::max(0, page_ - 1);
    } else if (e.key == Key::Char && e.ch == 'f' && region_.flag >= 0) {
      bool added = app.store.toggleFavourite(pack_, region_);
      if (added) app.checkAchievements();
    } else if (e.key == Key::Char && e.ch == 'l') {
      std::vector<int> looks;
      for (int look : info_.looks)
        if (look >= 0) looks.push_back(look);
      if (looks.empty()) app.toast("No lookalikes for this flag");
      else app.open<GridScreen>("Easily confused with", looks);
    } else if (e.key == Key::Char && e.ch == 'p') {
      std::vector<int> packs = info_.packs;
      if (packs.empty()) packs.push_back(pack_);
      app.open<PackListScreen>(packs);
    } else if (e.key == Key::Char && e.ch == 's') {
      app.sharePicture("flag-" + std::to_string(region_.flag));
    }
  }

 private:
  void drawFacts(Canvas& c, const PackInfo& pack, int x, int y, int width) {
    std::string kind = pack.kind + (pack.country.empty() ? "" : " · " + pack.country);
    c.textFit(F7, kind, x, y + 12, app.colors.text2, width);
    const char* labels[] = {"Depth", "Ratio", "Rank"};
    std::string values[] = {region_.niche >= 0 ? std::to_string(int(jsRound(region_.niche))) : "-",
                            info_.ratio.empty() ? "-" : info_.ratio,
                            region_.rank > 0 ? "#" + formatCount(region_.rank) : "-"};
    const int columns[] = {x, x + 35, x + 74}, widths[] = {33, 37, 45};
    for (int i = 0; i < 3; i++) {
      c.text(F6, labels[i], columns[i], y + 25, app.colors.text2);
      c.textFit(F9B, values[i], columns[i], y + 38, app.colors.text, widths[i]);
    }
    int chipX = x;
    for (size_t i = 0; i < info_.tinctures.size() && y <= 36; i++) {
      int t = info_.tinctures[i];
      if (t >= int(app.tinctures().size())) continue;
      int w = c.width(F6B, app.tinctures()[t].name) + 15;
      if (chipX + w > 237) {
        c.text(F6B, "+" + std::to_string(info_.tinctures.size() - i), chipX, y + 52, app.colors.text2);
        break;
      }
      c.card(chipX, y + 42, w, 13, 6, app.colors.card, app.colors.separator);
      c.round(chipX + 3, y + 45, 7, 7, 2, kGrey500);
      c.round(chipX + 4, y + 46, 5, 5, 1, rgb(app.tinctures()[t].color));
      c.text(F6B, app.tinctures()[t].name, chipX + 12, y + 52, app.colors.text);
      chipX += w + 2;
    }
    if (region_.flag < 0) {
      c.text(F7, "This place has no flag.", x, y + 52, app.colors.text2);
      return;
    }
    bool favourite = app.store.isFavourite(app.sd.pack(pack_).id, region_.id);
    std::string label = favourite ? "Favourite" : "Add favourite";
    int w = c.width(F7B, label) + 24;
    int buttonY = std::min(y + 57, 101);
    c.round(x, buttonY, w, 15, 7, favourite ? app.colors.tint : app.colors.card);
    uint16_t text = favourite ? app.colors.onTint : app.colors.text;
    drawHeart(app, x + 8, buttonY + 4, favourite, text);
    c.text(F7B, label, x + 18, buttonY + 11, text);
  }

  void drawDetails(Canvas& c, int x, int y, int width) {
    // Everything else the phone's page shows, flowed into pages of lines.
    std::vector<std::pair<std::string, bool>> lines;  // text, heading
    auto add = [&](const std::string& heading, const std::string& body) {
      if (body.empty()) return;
      lines.push_back({heading, true});
      for (const auto& l : c.wrap(F7, body, width)) lines.push_back({l, false});
    };
    add("Local name", region_.localName);
    std::string aliases;
    for (size_t i = 0; i < region_.aliases.size() && i < 4; i++) aliases += (i ? ", " : "") + region_.aliases[i];
    add("Also known as", aliases);
    add("Note", region_.note);
    if (region_.rank > 0) {
      int total = app.sd.rankedCount();
      int percentile = int(jsRound(100.0 * region_.rank / total));
      std::string text = "#" + formatCount(region_.rank) + " of " + formatCount(total) + " flags";
      if (percentile >= 95) text += ". More niche than " + std::to_string(std::min(percentile, 99)) + "% of the flags in the app.";
      else if (percentile < 10) text += ". One of the best-known flags.";
      else text += ", from best-known to most niche.";
      add("Nicheness", text);
    }
    if (region_.quizzable) {
      std::string status = seen_ ? masteryTitle(masteryOf(record_.state)) : "New";
      add("Your progress", status + " · correct " + std::to_string(seen_ ? record_.correct : 0) + " · missed " +
                               std::to_string(seen_ ? record_.incorrect : 0));
      if (seen_ && record_.state.lastReviewed >= 0) {
        int64_t days = (record_.state.due - app.platform.now() + kDayMs - 1) / kDayMs;
        add("Next review", days <= 0 ? "Now" : days == 1 ? "Tomorrow" : "In " + std::to_string(int(days)) + " days");
      }
      if (seen_ && masteryOf(record_.state) == Mastery::Familiar && !record_.state.typed)
        add("To master it", "Type its name in Type the Name.");
    }
    add("Pack", app.sd.pack(pack_).title);
    const int perPage = y > 32 ? 5 : 6;
    for (size_t i = perPage - 1; i < lines.size(); i += perPage)
      if (lines[i].second) lines.insert(lines.begin() + i, {"", false});
    pages_ = std::max(1, int(lines.size() + perPage - 1) / perPage);
    page_ = std::min(page_, pages_);
    int at = (page_ - 1) * perPage;
    for (int row = 0; row < perPage && at + row < int(lines.size()); row++) {
      const auto& line = lines[at + row];
      c.textFit(line.second ? F6B : F7, line.first, x, y + 12 + row * 12, line.second ? app.colors.text2 : app.colors.text, width);
    }
  }

  int pack_;
  Region region_;
  FlagInfo info_;
  Record record_;
  bool seen_ = false;
  int page_ = 0, pages_ = 1;
};

class ConfirmScreen : public Screen {
 public:
  ConfirmScreen(App& app, std::string title, std::string body, std::function<void()> action)
      : Screen(app), title_(std::move(title)), body_(std::move(body)), action_(std::move(action)) {}

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int y = 30;
    for (const auto& line : c.wrap(F11B, title_, 224)) c.text(F11B, line, 120, y, app.colors.text, Align::Center), y += 18;
    y += 3;
    for (const auto& line : c.wrap(F7, body_, 224)) c.text(F7, line, 120, y, app.colors.text2, Align::Center), y += 14;
    drawHints(app, {{"ok", "yes"}, {"`", "cancel"}});
  }

  Guide guide() override { return {"Are you sure?", {{"ok", "yes"}, {"`", "cancel"}}}; }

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

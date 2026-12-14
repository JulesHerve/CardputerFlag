// Favourites, achievements and the two tabs still to come.
#include <algorithm>

#include "matcher.h"
#include "screens.h"

namespace fh {

namespace {

constexpr int kDepthSample = 10;

/** One of each favourite flag, newest first. */
std::vector<Favourite> shelfFlags(const Store& store) {
  std::vector<Favourite> out;
  std::set<int> seen;
  for (auto it = store.favourites.rbegin(); it != store.favourites.rend(); ++it)
    if (seen.insert(it->flag).second) out.push_back(*it);
  return out;
}

/** The average depth of your deepest flags (up to ten). */
int shelfDepth(const std::vector<Favourite>& flags) {
  std::vector<int> depths;
  for (const auto& f : flags) depths.push_back(f.score10);
  std::sort(depths.rbegin(), depths.rend());
  if (depths.size() > size_t(kDepthSample)) depths.resize(kDepthSample);
  if (depths.empty()) return 0;
  int sum = 0;
  for (int d : depths) sum += d;
  return int(jsRound(sum / 10.0 / depths.size()));
}

std::string flagCount(size_t n) { return std::to_string(n) + (n == 1 ? " flag" : " flags"); }

// ---- A grid of flags: the unfolded favourites, and the rarest you know ----

class FlagsScreen : public ListScreen {
 public:
  FlagsScreen(App& app, std::string title, bool favourites) : ListScreen(app), title_(std::move(title)), favourites_(favourites) {
    resume();
  }

  void resume() override {
    flags_.clear();
    if (favourites_) {
      for (const auto& f : shelfFlags(app.store))
        if (!level_ || levelForScore(f.score10 / 10.0) == level_) flags_.push_back(f.flag);
    } else {
      // The most niche flags you know well, rarest first.
      std::vector<std::pair<int, int>> known;  // (rank, flag)
      std::set<int> seen;
      app.store.eachRecord([&](const std::string&, const std::string&, const Record& r) {
        if (masteryOf(r.state) >= Mastery::Familiar && r.rank > 0 && seen.insert(r.flag).second)
          known.push_back({r.rank, r.flag});
      });
      std::sort(known.rbegin(), known.rend());
      for (size_t i = 0; i < known.size() && i < 5; i++) flags_.push_back(known[i].second);
    }
    selected_ = std::max(0, std::min(selected_, int(flags_.size()) - 1));
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, title_, 150);
    if (favourites_) {
      std::string note = level_ ? std::string(levelTitle(level_)) + " · " + std::to_string(flags_.size()) : flagCount(flags_.size());
      c.text(F7, note, 233, 13, app.colors.text2, Align::Right);
    }
    const int columns = 5, rows = 3, count = int(flags_.size());
    int row = count ? selected_ / columns : 0;
    first_ = scrollFor(row, first_, rows, (count + columns - 1) / columns);
    for (int i = first_ * columns; i < count && i < (first_ + rows) * columns; i++) {
      int x = 6 + (i % columns) * 46, y = 19 + (i / columns - first_) * 28;
      if (i == selected_) c.round(x, y, 44, 27, 4, app.colors.tint);
      app.drawFlag(flags_[i], x + 4, y + 3, 36, 21);
    }
    if (count) {
      const FlagInfo& info = app.flag(flags_[selected_]);
      c.textFit(F9B, info.name, 120, 113, app.colors.text, 224, Align::Center);
    } else {
      c.text(F9B, favourites_ ? "No flags here yet" : "Nothing known well yet", 120, 62, app.colors.text2, Align::Center);
    }
    drawScrollMarks(app, first_, rows, (count + columns - 1) / columns, 20, 102);
    if (favourites_) drawHints(app, {{"ok", "open"}, {"1-5", "level"}, {"0", "all"}, {"`", "back"}});
    else drawHints(app, {{"ok", "open"}, {"`", "back"}});
  }

  void key(const KeyEvent& e) override {
    int count = int(flags_.size());
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Ok && count) openFlagByImage(app, flags_[selected_]);
    else if (e.key == Key::Left && count) selected_ = (selected_ + count - 1) % count;
    else if (e.key == Key::Right && count) selected_ = (selected_ + 1) % count;
    else if (e.key == Key::Up && selected_ >= 5) selected_ -= 5;
    else if (e.key == Key::Down && count) selected_ = std::min(count - 1, selected_ + 5);
    else if (favourites_ && e.key == Key::Char && e.ch >= '0' && e.ch <= '5') {
      level_ = e.ch - '0';
      selected_ = first_ = 0;
      resume();
    }
  }

 private:
  std::string title_;
  bool favourites_;
  std::vector<int> flags_;
  int level_ = 0;
};

// ---- Caught and total at each level ----

class DepthScreen : public Screen {
 public:
  explicit DepthScreen(App& app) : Screen(app), totals_(app.sd.levelTotals()), caught_(kNicheLevels + 1, 0) {
    for (const auto& f : shelfFlags(app.store)) caught_[levelForScore(f.score10 / 10.0)]++;
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "By depth");
    for (int level = 1; level <= kNicheLevels; level++) {
      int y = 21 + (level - 1) * 19;
      c.text(F9B, levelTitle(level), 8, y + 11, app.colors.text);
      c.round(72, y + 4, 110, 7, 3, app.colors.fill);
      if (caught_[level] && totals_[level])
        c.round(72, y + 4, std::max(7, 110 * caught_[level] / totals_[level]), 7, 3, app.colors.tint);
      c.text(F7, std::to_string(caught_[level]) + " / " + formatCount(totals_[level]), 233, y + 11, app.colors.text2, Align::Right);
    }
    drawHints(app, {{"`", "back"}});
  }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) app.pop();
  }

 private:
  std::vector<int> totals_, caught_;
};

// ---- Achievements ----

class AchievementsScreen : public ListScreen {
 public:
  explicit AchievementsScreen(App& app) : ListScreen(app), stats_(app.store.stats(app.today())) {
    for (const auto& group : achievementGroups())
      for (const char* id : group.ids)
        for (const auto& a : achievements())
          if (std::string(a.id) == id) rows_.push_back({&a, &group});
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int flying = 0;
    for (const auto& a : achievements()) flying += a.value(stats_) >= a.goal;
    drawTitle(app, "Achievements", 130);
    c.text(F7, std::to_string(flying) + " of " + std::to_string(achievements().size()) + " flying", 233, 13, app.colors.text2,
           Align::Right);
    const int visible = 4, count = int(rows_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 18;
      const Achievement& a = *rows_[i].first;
      const AchievementGroup& group = *rows_[i].second;
      int value = std::min(a.value(stats_), a.goal);
      bool on = i == selected_, done = value >= a.goal;
      if (on) c.card(6, y, 228, 17, 4, app.colors.card, app.colors.tint);
      // A pennant that fills with its group's colour as you get closer.
      c.fill(10, y + 3, 1, 12, app.colors.text2);
      c.triangle(11, y + 3, 27, y + 7, 11, y + 11, app.colors.fill);
      int reach = 16 * value / std::max(1, a.goal);
      if (reach > 0) {
        c.clip(11, y + 3, reach, 9);
        c.triangle(11, y + 3, 27, y + 7, 11, y + 11, rgb(group.color));
        c.unclip();
      }
      c.textFit(F9B, a.title, 31, y + 12, app.colors.text, 144);
      c.text(F7, done ? "flying" : formatCount(value) + "/" + formatCount(a.goal), 229, y + 12, app.colors.text2, Align::Right);
    }
    if (count) {
      const Achievement& a = *rows_[selected_].first;
      int line = 102;
      for (const auto& l : c.wrap(F7B, std::string(rows_[selected_].second->title) + " · " + a.detail, 232)) {
        if (line > 115) break;
        c.text(F7B, l, 120, line, app.colors.text, Align::Center), line += 12;
      }
    }
    drawScrollMarks(app, first_, visible, count, 20, 90);
    drawHints(app, {{"; .", "move"}, {"`", "back"}});
  }

  void key(const KeyEvent& e) override {
    if (move(e, int(rows_.size()))) return;
    if (e.key == Key::Back) app.pop();
  }

 private:
  AchievementStats stats_;
  std::vector<std::pair<const Achievement*, const AchievementGroup*>> rows_;
};

// ---- Favourites ----

class ShelfScreen : public Screen {
 public:
  explicit ShelfScreen(App& app) : Screen(app) { resume(); }
  int tab() const override { return 3; }
  void resume() override { flags_ = shelfFlags(app.store); }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    c.text(F13, "Favourites", 7, 14, app.colors.text);
    drawPill(app, 233 - pillWidth(app, "S · Share"), 4, "S · Share", false);

    // Your depth, on Or.
    c.round(6, 19, 95, 96, 6, kOr);
    int depth = shelfDepth(flags_);
    int level = levelForScore(depth);
    c.text(F7, "Your depth", 11, 32, kSable);
    c.text(F30, std::to_string(depth), 11, 61, kSable);
    drawLadder(app, 11, 67, flags_.empty() ? 0 : level, 15, kSable, rgb(0xE0B81A));
    if (!flags_.empty()) drawLevelTag(app, level, 97, 73);
    std::string next;
    if (flags_.empty()) next = "Add favourites to start.";
    else if (level < kNicheLevels)
      next = std::to_string(levelFloor(level + 1) - depth) + " to " + levelTitle(level + 1);
    else next = "As deep as it goes.";
    int y = flags_.empty() ? 85 : 98;
    for (const auto& l : c.wrap(F6, next, 87)) {
      if (y > 112) break;
      c.text(F6, l, 11, y, kSable);
      y += 12;
    }

    c.text(F9B, flagCount(flags_.size()), 108, 31, app.colors.text);
    // The newest six, fanned.
    int shown = std::min(6, int(flags_.size()));
    for (int i = shown - 1; i >= 0; i--) app.drawFlag(flags_[i].flag, 108 + i * 18, 37 + (i % 2) * 2, 33, 22);
    if (shown) {
      std::string names;
      for (int i = 0; i < std::min(3, shown); i++) names += (i ? ", " : "") + app.flag(flags_[i].flag).name;
      if (flags_.size() > 3) names += " and " + std::to_string(flags_.size() - 3) + " more";
      c.textFit(F6, names, 108, 75, app.colors.text2, 128);
    }
    int x = 108;
    x += drawPill(app, x, 81, "U Unfold", true, F7B, 15, 5) + 4;
    drawPill(app, x, 81, "D Depth", false, F7B, 15, 5);
    x = 108;
    x += drawPill(app, x, 99, "A Awards", false, F7B, 15, 5) + 4;
    drawPill(app, x, 99, "R Rarest", false, F7B, 15, 5);
    drawTabBar(app, 3);
  }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Ok) {
      app.open<FlagsScreen>("Unfolded", true);
    } else if (e.key == Key::Char) {
      if (e.ch == 'u') app.open<FlagsScreen>("Unfolded", true);
      else if (e.ch == 'd') app.open<DepthScreen>();
      else if (e.ch == 'a') openAchievements(app);
      else if (e.ch == 'r') app.open<FlagsScreen>("Rarest flags you know", false);
      else if (e.ch == 's') app.sharePicture("favourites");
    }
  }

 private:
  std::vector<Favourite> flags_;
};

class LaterScreen : public Screen {
 public:
  LaterScreen(App& app, int tab, std::string title, std::string body)
      : Screen(app), tab_(tab), title_(std::move(title)), body_(std::move(body)) {}
  int tab() const override { return tab_; }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, title_);
    int y = 56;
    for (const auto& l : c.wrap(F9B, body_, 224)) c.text(F9B, l, 120, y, app.colors.text2, Align::Center), y += 17;
    drawTabBar(app, tab_);
  }
  void key(const KeyEvent&) override {}

 private:
  int tab_;
  std::string title_, body_;
};

}  // namespace

std::unique_ptr<Screen> makeShelfTab(App& app) { return std::unique_ptr<Screen>(new ShelfScreen(app)); }
void openAchievements(App& app) { app.open<AchievementsScreen>(); }

std::unique_ptr<Screen> makeTab(App& app, int tab) {
  switch (tab) {
    case 1:
      return makeLearnTab(app);
    case 2:
      return std::unique_ptr<Screen>(new LaterScreen(app, 2, "Atlas", "Your progress maps come later."));
    case 3:
      return makeShelfTab(app);
    case 4:
      return std::unique_ptr<Screen>(
          new LaterScreen(app, 4, "Friends", "Phone pairing, leaderboards and duels come later."));
    default:
      return makeTodayTab(app);
  }
}

}  // namespace fh

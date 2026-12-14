// The Favourites tab and achievements.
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
    std::string note;
    if (favourites_) note = level_ ? std::string(levelTitle(level_)) + " · " + std::to_string(flags_.size()) : flagCount(flags_.size());
    drawTitle(app, title_, note);
    const int columns = 5, rows = 2, count = int(flags_.size());
    const int row = count ? selected_ / columns : 0;
    first_ = scrollFor(row, first_, rows, (count + columns - 1) / columns);
    for (int i = first_ * columns; i < count && i < (first_ + rows) * columns; i++) {
      const int x = 6 + (i % columns) * 62, y = 52 + (i / columns - first_) * 55;
      if (i == selected_) c.round(x, y, 59, 52, 8, app.colors.tint);
      app.drawFlag(flags_[i], x + 4, y + 8, 51, 36);
    }
    if (count) {
      const std::string& name = app.flag(flags_[selected_]).name;
      const Font& font = c.width(F22, name) <= 300 ? F22 : F17B;
      c.textFit(font, name, 160, count > columns ? std::min(194, app.bottom() - 12) : 164, app.colors.text, 300,
                Align::Center);
    } else {
      c.text(F19B, favourites_ ? "No flags here yet" : "Nothing known well yet", 160, 131, app.colors.text2, Align::Center);
    }
    drawScrollMarks(app, first_, rows, (count + columns - 1) / columns, 54, 158);
  }

  std::vector<Hint> hints() override {
    if (favourites_) return {{"; . , /", "move"}, {"ok", "open"}, {"1-5", "level"}, {"0", "all"}, {"`", "back"}};
    return {{"; . , /", "move"}, {"ok", "open"}, {"`", "back"}};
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
      const int middle = 56 + (level - 1) * 32;
      c.text(F17B, levelTitle(level), 12, middle + 6, app.colors.text);
      c.round(104, middle - 4, 130, 9, 4, app.colors.separator);
      if (caught_[level] && totals_[level])
        c.round(104, middle - 4, std::max(9, 130 * caught_[level] / totals_[level]), 9, 4, app.colors.tint);
      c.text(F15, std::to_string(caught_[level]) + " / " + formatCount(totals_[level]), 308, middle + 5, app.colors.text2,
             Align::Right);
    }
  }

  std::vector<Hint> hints() override { return {{"`", "back"}}; }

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
          if (std::string(a.id) == id && std::string(id).rfind("daily-", 0) != 0) rows_.push_back({&a, &group});
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int flying = 0;
    for (const auto& row : rows_) flying += row.first->value(stats_) >= row.first->goal;
    drawTitle(app, "Achievements", std::to_string(flying) + " of " + std::to_string(rows_.size()) + " flying");
    const int visible = (app.bottom() - 81) / 32, count = int(rows_.size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 41 + row * 32;
      const Achievement& a = *rows_[i].first;
      const AchievementGroup& group = *rows_[i].second;
      const int value = std::min(a.value(stats_), a.goal);
      const bool on = i == selected_, done = value >= a.goal;
      if (on) c.card(6, y, 308, 31, 8, app.colors.background, app.colors.tint, 2);
      // A pennant that fills with its group's colour as you get closer.
      c.fill(16, y + 7, 2, 18, app.colors.keyBorder);
      c.triangle(18, y + 7, 33, y + 13, 18, y + 19, app.colors.separator);
      const int reach = 15 * value / std::max(1, a.goal);
      if (reach > 0) {
        c.clip(18, y + 7, reach, 12);
        c.triangle(18, y + 7, 33, y + 13, 18, y + 19, rgb(group.color));
        c.unclip();
      }
      c.textFit(F17B, a.title, 40, y + 21, app.colors.text, 200);
      c.text(F15, done ? "flying" : formatCount(value) + "/" + formatCount(a.goal), 306, y + 21, app.colors.text2,
             Align::Right);
    }
    if (count) {
      const Achievement& a = *rows_[selected_].first;
      const AchievementGroup& of = *rows_[selected_].second;
      const std::string heading = std::string(of.id) == "streaks" ? "Streaks" : of.title;
      int line = 41 + visible * 32 + 19;
      for (const auto& l : c.wrap(F15B, heading + " · " + a.detail, 296)) {
        if (line > app.bottom() - 3) break;
        c.text(F15B, l, 12, line, app.colors.text), line += 17;
      }
    }
    drawScrollMarks(app, first_, visible, count, 42, 41 + visible * 32 - 4);
  }

  std::vector<Hint> hints() override { return {{"; .", "scroll"}, {"`", "back"}}; }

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
  int tab() const override { return 1; }
  void resume() override { flags_ = shelfFlags(app.store); }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTabs(app, 1, false);

    // Your depth, on Or, centred in the room between the tabs and the keys.
    const int high = flags_.empty() ? 136 : 116, top = (34 + app.bottom() - high) / 2;
    const int depth = shelfDepth(flags_), level = levelForScore(depth);
    c.round(6, top, 148, high, 9, kOr);
    c.text(F15B, "Your depth", 16, top + 20, kSable);
    c.text(F50, std::to_string(depth), 16, top + 65, kSable);
    drawLadder(app, 16, top + 80, flags_.empty() ? 0 : level, 24, kSable, kOrDeep);
    std::string next;
    if (flags_.empty()) next = "Add favourites to start.";
    else if (level < kNicheLevels)
      next = std::to_string(levelFloor(level + 1) - depth) + " to " + levelTitle(level + 1);
    else next = "As deep as it goes.";
    int y = top + 104;
    for (const auto& l : c.wrap(F17B, next, 134)) {
      if (y > top + high - 6) break;
      c.text(F17B, l, 16, y, kSable);
      y += 20;
    }

    constexpr int x = 162;
    if (flags_.empty()) {
      c.text(F22, flagCount(0), x, top + 75, app.colors.text);
      return;
    }
    c.text(F22, flagCount(flags_.size()), x, top + 24, app.colors.text);
    const int shown = std::min(5, int(flags_.size()));
    for (int i = 0; i < shown; i++) app.drawFlag(flags_[i].flag, x + i * 31, top + 39, 30, 22);
    std::string names;
    for (int i = 0; i < std::min(3, shown); i++) names += (i ? ", " : "") + app.flag(flags_[i].flag).name;
    if (flags_.size() > 3) names += " and " + std::to_string(flags_.size() - 3) + " more";
    c.textFit(F14, names, x, top + 81, app.colors.text2, 152);
    drawLevelTag(app, level, x + levelTagWidth(app, level), top + 92);
  }

  std::vector<Hint> hints() override {
    return {{"U", "unfold"}, {"D", "depth"}, {"A", "awards"}, {"R", "rarest"}, {"S", "share"}, {"0", "settings"}};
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

}  // namespace

std::unique_ptr<Screen> makeShelfTab(App& app) { return std::unique_ptr<Screen>(new ShelfScreen(app)); }
void openAchievements(App& app) { app.open<AchievementsScreen>(); }

std::unique_ptr<Screen> makeTab(App& app, int tab) {
  switch (tab) {
    case 1:
      return makeShelfTab(app);
    default:
      return makeLearnTab(app);
  }
}

}  // namespace fh

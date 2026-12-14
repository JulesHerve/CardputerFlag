// The Favourites tab: the top bar and your flags in a grid. Typing searches them.
#include <algorithm>

#include "matcher.h"
#include "screens.h"

namespace fh {

namespace {

constexpr int kColumns = 4;

class ShelfScreen : public ListScreen {
 public:
  explicit ShelfScreen(App& app) : ListScreen(app) { resume(); }
  int tab() const override { return 1; }
  /** While searching, digits are text. Before that, 1, 2 and 0 still work. */
  TextMode textMode() const override { return field_.text.empty() ? TextMode::None : TextMode::Name; }
  void resume() override { filter(); }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    const bool searching = !field_.text.empty();
    // What's being typed takes the top bar's place: digits are text then, so no tab could be picked.
    const int top = searching ? 44 : 36, rows = 4, high = (kHeight - top) / rows, count = int(flags_.size());
    if (searching) drawField(app, field_.text, "", 4, 4, 312, 36);
    else drawTabs(app, 1);
    if (!count) {
      if (searching) {
        c.text(F19B, "Nothing found", kWidth / 2, 140, app.colors.text2, Align::Center);
      } else {
        c.text(F19B, "No favourites yet", kWidth / 2, 116, app.colors.text, Align::Center);
        c.text(F15, "Press F on a flag's page to add it.", kWidth / 2, 142, app.colors.text2, Align::Center);
      }
      return;
    }
    const int lines = (count + kColumns - 1) / kColumns;
    first_ = scrollFor(selected_ / kColumns, first_, rows, lines);
    for (int i = first_ * kColumns; i < count && i < (first_ + rows) * kColumns; i++) {
      const int x = 1 + (i % kColumns) * 78, y = top + (i / kColumns - first_) * high;
      if (i == selected_) c.round(x, y + 1, 78, high - 2, 7, app.colors.tint);
      app.drawFlag(flags_[i], x + 4, y + 5, 70, high - 10);
    }
    drawScrollMarks(app, first_, rows, lines, top + 4, kHeight - 4);
  }

  void key(const KeyEvent& e) override {
    const int count = int(flags_.size());
    // , and / are the left and right arrows here, also while searching: no flag needs them.
    const bool left = e.key == Key::Left || (e.key == Key::Char && e.ch == ',');
    const bool right = e.key == Key::Right || (e.key == Key::Char && e.ch == '/');
    if (e.key == Key::Back) {
      if (field_.text.empty()) app.showTab(0);
      else search("");
    } else if (e.key == Key::Ok) {
      if (count) openFlagByImage(app, flags_[selected_]);
    } else if (left) {
      if (count) selected_ = (selected_ + count - 1) % count;
    } else if (right) {
      if (count) selected_ = (selected_ + 1) % count;
    } else if (e.key == Key::Up) {
      if (selected_ >= kColumns) selected_ -= kColumns;
    } else if (e.key == Key::Down) {
      if (count) selected_ = std::min(count - 1, selected_ + kColumns);
    } else if (field_.key(e)) {
      selected_ = first_ = 0;
      filter();
    }
  }

 private:
  void search(const std::string& text) {
    field_.text = text;
    selected_ = first_ = 0;
    filter();
  }

  /** One of each favourite flag, newest first; while searching, those whose names match. */
  void filter() {
    flags_.clear();
    std::set<int> seen;
    for (auto it = app.store.favourites.rbegin(); it != app.store.favourites.rend(); ++it)
      if (seen.insert(it->flag).second) flags_.push_back(it->flag);
    std::string needle = fold(field_.text);
    while (!needle.empty() && needle.back() == ' ') needle.pop_back();
    while (!needle.empty() && needle.front() == ' ') needle.erase(0, 1);
    if (!needle.empty()) {
      std::set<int> found;
      app.sd.search([&](const char* text, int flag) {
        if (seen.count(flag) && std::string(text).find(needle) != std::string::npos) found.insert(flag);
        return true;
      });
      flags_.erase(std::remove_if(flags_.begin(), flags_.end(), [&](int f) { return !found.count(f); }), flags_.end());
    }
    selected_ = std::max(0, std::min(selected_, int(flags_.size()) - 1));
  }

  TextField field_;
  std::vector<int> flags_;
};

}  // namespace

std::unique_ptr<Screen> makeShelfTab(App& app) { return std::unique_ptr<Screen>(new ShelfScreen(app)); }

std::unique_ptr<Screen> makeTab(App& app, int tab) {
  switch (tab) {
    case 1:
      return makeShelfTab(app);
    default:
      return makeLearnTab(app);
  }
}

}  // namespace fh

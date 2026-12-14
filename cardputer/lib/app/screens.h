// Screens opened from more than one place.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "app.h"
#include "ui.h"

namespace fh {

/** Which packs can be studied. Purchases can't be read until pairing (milestone 5). */
bool isUnlocked(const PackInfo& pack);

std::unique_ptr<Screen> makeTodayTab(App& app);
std::unique_ptr<Screen> makeLearnTab(App& app);
std::unique_ptr<Screen> makeShelfTab(App& app);

void openPack(App& app, int pack);
void openFlag(App& app, int pack, int region);
/** A flag's page from its image alone (search, favourites, lookalikes). */
void openFlagByImage(App& app, int flag);
void openSettings(App& app);
void openDaily(App& app);
void openQuizSetup(App& app, int pack);
void openStudy(App& app, int pack);
void openAchievements(App& app);
void openNiches(App& app);

/** ok runs `action` and closes; ` cancels. */
void openConfirm(App& app, const std::string& title, const std::string& body, std::function<void()> action);

/** Base for a list moved with ; and . */
class ListScreen : public Screen {
 public:
  using Screen::Screen;

 protected:
  int selected_ = 0, first_ = 0;
  /** True if the key moved the selection. */
  bool move(const KeyEvent& e, int count) {
    if (e.key != Key::Up && e.key != Key::Down) return false;
    if (count > 0) selected_ = (selected_ + (e.key == Key::Up ? count - 1 : 1)) % count;
    return true;
  }
};

/** A one-line text box. */
struct TextField {
  std::string text;
  size_t limit = 40;
  /** True if the key edited the text. */
  bool key(const KeyEvent& e) {
    if (e.key == Key::Char && e.ch >= 32) {
      if (text.size() < limit) text += e.ch;
      return true;
    }
    if (e.key == Key::Del) {
      if (!text.empty()) text.pop_back();
      return true;
    }
    return false;
  }
};
void drawField(App& app, const std::string& text, const std::string& placeholder, int x, int y, int w, int h,
               bool secret = false);

}  // namespace fh

// The running app: a stack of screens, the card, the stored progress and the picture.
#pragma once
#include <list>
#include <memory>
#include <string>
#include <vector>

#include "canvas.h"
#include "platform.h"
#include "sdformat.h"
#include "store.h"

namespace fh {

/** The app's colours (flaggapp/src/theme.ts), as RGB565. */
struct Palette {
  uint16_t background, card, text, text2, text3, separator, fill, tint, onTint, danger, specimen, ink, onInk, blush;
};
extern const uint16_t kOr, kOrDeep, kSable, kPaper, kWhite, kGrey300, kGrey500, kGrey700;
Palette paletteFor(bool dark);

class App;

enum class TextMode { None, Name, Raw };

struct Hint {
  const char* key;
  const char* label;
};

/** What the small screen lists: the keys that work on the screen shown. */
struct Guide {
  const char* title = "";
  std::vector<Hint> keys;
};

/** While the small screen is the key guide, the big one shows this many rows: no bars. */
constexpr int kGuideRows = 120;

class Screen {
 public:
  explicit Screen(App& app) : app(app) {}
  virtual ~Screen() = default;
  virtual void draw(Canvas& c) = 0;
  virtual void key(const KeyEvent& event) = 0;
  /** While typing, letters are text: no letter or number shortcuts. */
  virtual TextMode textMode() const { return TextMode::None; }
  virtual void tick() {}
  /** 0 or 1 for the two tab screens, where 1 and 2 switch tabs. */
  virtual int tab() const { return -1; }
  /** No keys: the small screen shows a copy of the big one. */
  virtual Guide guide() { return {}; }
  /** Shown again after a screen above it closed. */
  virtual void resume() {}
  /** Another screen is opening over this one: free what resume() can read back. */
  virtual void cover() {}

 protected:
  App& app;
};

class App {
 public:
  explicit App(Platform& platform);

  void begin();
  /** A key as printed (platform), before it is read as a direction or text. */
  void input(KeyEvent event);
  /** Timers, the idle screen and redrawing. Call often. */
  void loop();

  Platform& platform;
  SdData sd;
  Store store;
  Canvas canvas;
  Palette colors;

  void push(std::unique_ptr<Screen> screen);
  void replace(std::unique_ptr<Screen> screen);
  void pop();
  void showTab(int tab);
  template <class T, class... Args>
  void open(Args&&... args) {
    push(std::unique_ptr<Screen>(new T(*this, std::forward<Args>(args)...)));
  }
  template <class T, class... Args>
  void swapTo(Args&&... args) {
    replace(std::unique_ptr<Screen>(new T(*this, std::forward<Args>(args)...)));
  }
  void redraw() { dirty_ = true; }
  /** Draws the current screen to the display now (before something slow). */
  void show();
  void toast(const std::string& message, uint32_t ms = 2200);
  void applySettings();
  /** Switches the small screen between the key guide and a copy of the big one. */
  void toggleSmallScreen();
  /** True while the keys are on the small screen, so screens leave their bars out. */
  bool guiding() const { return guiding_; }

  int today();
  LocalTime localNow() { return platform.localTime(platform.now()); }

  /** Forgets the decoded pictures, before something that needs the memory. */
  bool dropPictures() {
    const bool had = !images_.empty();
    images_.clear();
    return had;
  }
  /** A flag's record, from a small cache. */
  const FlagInfo& flag(int index);
  /** The colours flags are tagged with, read once: a flag page then needs no extra file. */
  const std::vector<Tincture>& tinctures() {
    if (tinctures_.empty()) tinctures_ = sd.tinctureTable();
    return tinctures_;
  }
  /** Draws a flag as large as fits in the box, centred. Returns the area it covers. */
  struct Area {
    int x, y, w, h;
  };
  Area drawFlag(int flag, int x, int y, int w, int h, bool mat = true);
  /** Part of a flag's large image (the Flag Hunt tiles). */
  const std::vector<uint8_t>& pixels(int flag, ImageSize size);

  /** Looks for newly earned achievements and says so. */
  void checkAchievements();
  void beep(Beep kind);

  /** Saves the screen as a picture in /fh/share on the card. */
  void sharePicture(const std::string& name);

 private:
  struct Cached {
    int flag;
    int size;
    std::vector<uint8_t> bytes;
  };
  void apply();
  void render();

  std::vector<std::unique_ptr<Screen>> stack_;
  // Screen changes wait until the key that asked for them has been handled.
  struct Change {
    enum { Push, Replace, Pop, Tab } kind;
    std::unique_ptr<Screen> screen;
    int tab = 0;
  };
  std::vector<Change> changes_;
  std::list<Cached> images_;
  std::vector<Tincture> tinctures_;
  std::list<std::pair<int, FlagInfo>> infos_;
  std::string toast_;
  std::vector<std::string> waiting_;  // toasts still to show
  uint32_t toastUntil_ = 0, lastKey_ = 0;
  bool dirty_ = true, asleep_ = false;
  int lastMinute_ = -1;
  bool guiding_ = false;
  std::string shownGuide_;  // what the small screen holds, to redraw it only on a change
};

/** The tab screens: 0 Learn, 1 Favourites. */
std::unique_ptr<Screen> makeTab(App& app, int tab);
std::unique_ptr<Screen> makeIdle(App& app);
std::unique_ptr<Screen> makeMessage(App& app, const std::string& title, const std::string& body);

}  // namespace fh

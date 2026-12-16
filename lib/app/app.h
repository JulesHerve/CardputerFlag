// The running app: a stack of screens, the card, the stored progress and the picture.
#pragma once
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <vector>

#include "canvas.h"
#include "platform.h"
#include "sdformat.h"
#include "store.h"

namespace fh {

/** The app's colours, as RGB565. */
struct Palette {
  uint16_t background, card, text, text2, text3, separator, keyBorder, keyBar, tint, onTint, danger, specimen, ink,
      onInk, flagEdge;
};
extern const uint16_t kOr, kOrDeep, kSable, kPaper, kWhite, kGrey300, kGrey500, kGrey700;
struct Accent {
  const char* name;
  uint32_t color;  // 0: the classic black (light) or yellow (dark)
};
constexpr int kAccentCount = 7;
extern const Accent kAccents[kAccentCount];
Palette paletteFor(bool dark, int accent = 0);

class App;

enum class TextMode { None, Name, Raw };

struct Hint {
  const char* key;
  const char* label;
};

/** What a screen puts on the Cardputer's own screen, above its keys. Never an answer. */
struct Status {
  std::string title, big, line;
  float timeLeft = -1;  // of a timed round, 1 down to 0
};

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
  /** The keys that work here, listed in the bar along the bottom. None: no bar. */
  virtual std::vector<Hint> hints() { return {}; }
  virtual Status status() { return {}; }
  /** A shallower key bar, to leave more room. */
  virtual bool smallKeys() const { return false; }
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
  /** Where the key bar starts: a screen's own content ends here. */
  int bottom() const { return bottom_; }
  /** Draws the current screen, without any message, handing over each strip in turn
   *  (for pictures of the screen). `fromBottom` starts with the lowest strip. */
  void capture(const std::function<void(const uint16_t* rows, int top, int count)>& sink, bool fromBottom = false);
  /** Draws the current screen to the display now (before something slow). */
  void show();
  void toast(const std::string& message, uint32_t ms = 2200);
  void applySettings();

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
  /** Draws a flag as large as fits in the box, centred, inside a border if asked for.
   *  Returns the area the flag covers. */
  struct Area {
    int x, y, w, h;
  };
  Area drawFlag(int flag, int x, int y, int w, int h, int border = 0, uint16_t borderColor = 0xFFFF);
  /** A flag's stored picture at one of its sizes. */
  const std::vector<uint8_t>& pixels(int flag, ImageSize size);

  /** Draws a flag as large as the screen, from the card's large pictures. False if the card
   *  has none. */
  bool drawBigFlag(int flag);

  void beep(Beep kind);

  /** Saves the screen as "<title>.bmp" in /fh/share on the card. `flag` tells flags of the
   *  same name apart. */
  void savePicture(const std::string& title, int flag);

 private:
  struct Cached {
    int flag;
    int size;
    std::vector<uint8_t> bytes;
  };
  void apply();
  void render();
  /** The key bar's list and height for the screen shown, before drawing its strips. */
  void layOut();
  void drawStrip(int top, bool messages);
  /** Redraws the small screen if anything on it has changed. */
  void renderSmall();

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
  uint32_t toastUntil_ = 0, lastKey_ = 0;
  bool dirty_ = true, asleep_ = false;
  int lastMinute_ = -1;
  int bottom_ = kHeight;
  bool smallKeys_ = false;
  std::string smallShown_;  // what the small screen holds, to redraw it only when that changes
  uint32_t smallCheckedAt_ = 0, batteryAt_ = 0;
  int battery_ = -1;
  std::vector<Hint> hints_;
};

/** The tab screens: 0 Learn, 1 Favourites. */
std::unique_ptr<Screen> makeTab(App& app, int tab);
std::unique_ptr<Screen> makeIdle(App& app);
std::unique_ptr<Screen> makeMessage(App& app, const std::string& title, const std::string& body);

}  // namespace fh

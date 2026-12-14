// Settings, the clock, Wi-Fi, and the idle and message screens.
#include <algorithm>
#include <cstdio>

#include "screens.h"

namespace fh {

namespace {

const char* const kWeekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

std::string shortDate(const LocalTime& t) {
  return std::string(kWeekdays[weekday(dayNumber(t.year, t.month, t.day))]) + " " + std::to_string(t.day) + " " +
         kMonths[(t.month + 11) % 12];
}

std::string clockText(const LocalTime& t) {
  char buffer[8];
  std::snprintf(buffer, sizeof(buffer), "%02d:%02d", t.hour, t.minute);
  return buffer;
}

struct TimeZone {
  const char* name;
  const char* posix;
};
const TimeZone kZones[] = {
    {"United Kingdom", "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Ireland, Portugal", "WET0WEST,M3.5.0/1,M10.5.0"},
    {"Central Europe", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Eastern Europe", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
    {"US Eastern", "EST5EDT,M3.2.0,M11.1.0"},
    {"US Central", "CST6CDT,M3.2.0,M11.1.0"},
    {"US Mountain", "MST7MDT,M3.2.0,M11.1.0"},
    {"US Pacific", "PST8PDT,M3.2.0,M11.1.0"},
    {"India", "IST-5:30"},
    {"China, Singapore", "CST-8"},
    {"Japan, Korea", "JST-9"},
    {"Australia East", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"UTC", "UTC0"},
};
constexpr int kZoneCount = int(sizeof(kZones) / sizeof(kZones[0]));

// ---- Settings ----

class SettingsScreen : public ListScreen {
 public:
  using ListScreen::ListScreen;

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "Settings");
    int battery = app.platform.battery();
    if (battery >= 0) c.text(F7, "Battery " + std::to_string(battery) + "%", 233, 13, app.colors.text2, Align::Right);
    Settings& s = app.store.settings;
    std::string zone = s.timeZone;
    for (const auto& z : kZones)
      if (s.timeZone == z.posix) zone = z.name;
    std::string network = app.platform.wifiNetwork();
    LocalTime t = app.localNow();
    std::pair<std::string, std::string> rows[] = {
        {"Appearance", s.dark ? "Dark" : "Light"},
        {"Sound", s.sound ? "On" : "Off"},
        {"Small screen", s.keyGuide ? "Key guide" : "Same as big"},
        {"Brightness", std::to_string((s.brightness * 100 + 127) / 255) + "%"},
        {"Idle screen", s.idleMinutes ? "after " + std::to_string(s.idleMinutes) + " min" : "Off"},
        {"Wi-Fi clock", network.empty() ? "" : network},
        {"Set clock", app.platform.clockSet() ? shortDate(t) + " " + clockText(t) : "not set"},
        {"Time zone", zone},
        {"Achievements", ""},
        {"Flag data", "version " + app.sd.source()},
    };
    const int visible = 6, count = kRows;
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 16;
      bool on = i == selected_;
      if (on) c.round(6, y, 228, 15, 4, app.colors.tint);
      uint16_t text = on ? app.colors.onTint : app.colors.text;
      int w = c.textFit(F9B, rows[i].first, 11, y + 11, text, 140);
      c.textFit(F7, rows[i].second, 228, y + 11, on ? app.colors.onTint : app.colors.text2, 208 - w, Align::Right);
    }
    drawScrollMarks(app, first_, visible, count, 20, 114);
    drawHints(app, {{"; .", "move"}, {"ok", "change"}, {"`", "back"}});
  }

  void key(const KeyEvent& e) override;
  Guide guide() override { return {"Settings", {{"; .", "choose"}, {"ok", "change"}, {", /", "adjust"}, {"`", "back"}}}; }

 private:
  static constexpr int kRows = 10;
};

// ---- The clock ----

class ClockScreen : public Screen {
 public:
  explicit ClockScreen(App& app) : Screen(app), t_(app.localNow()) {
    if (!app.platform.clockSet()) t_ = {2026, 1, 1, 12, 0};
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "Date and time");
    const std::string values[] = {std::to_string(t_.day), kMonths[t_.month - 1], std::to_string(t_.year),
                                  pad(t_.hour), pad(t_.minute)};
    const char* labels[] = {"Day", "Month", "Year", "Hour", "Minute"};
    const int xs[] = {24, 70, 122, 176, 214};
    const int ws[] = {34, 44, 46, 32, 32};
    for (int i = 0; i < 5; i++) {
      c.text(F6, labels[i], xs[i], 45, app.colors.text2, Align::Center);
      c.round(xs[i] - ws[i] / 2, 50, ws[i], 24, 5, i == field_ ? app.colors.tint : app.colors.card);
      c.text(F11B, values[i], xs[i], 66, i == field_ ? app.colors.onTint : app.colors.text, Align::Center);
    }
    c.text(F9B, shortDate(t_), 120, 96, app.colors.text, Align::Center);
    drawHints(app, {{", /", "field"}, {"; .", "change"}, {"ok", "set"}, {"`", "back"}});
  }

  Guide guide() override {
    return {"Date and time", {{", /", "field"}, {"; .", "change"}, {"ok", "set"}, {"`", "back"}}};
  }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Left) field_ = (field_ + 4) % 5;
    else if (e.key == Key::Right) field_ = (field_ + 1) % 5;
    else if (e.key == Key::Up || e.key == Key::Down) change(e.key == Key::Up ? 1 : -1);
    else if (e.key == Key::Ok) {
      app.platform.setClock(t_);
      app.toast("Clock set");
      app.pop();
    }
  }

 private:
  static std::string pad(int v) { return (v < 10 ? "0" : "") + std::to_string(v); }
  static int wrap(int v, int low, int high) { return v < low ? high : v > high ? low : v; }
  void change(int by) {
    if (field_ == 0) t_.day += by;
    if (field_ == 1) t_.month = wrap(t_.month + by, 1, 12);
    if (field_ == 2) t_.year = wrap(t_.year + by, 2025, 2099);
    if (field_ == 3) t_.hour = wrap(t_.hour + by, 0, 23);
    if (field_ == 4) t_.minute = wrap(t_.minute + by, 0, 59);
    int next = t_.month == 12 ? daysFromCivil(t_.year + 1, 1, 1) : daysFromCivil(t_.year, t_.month + 1, 1);
    int length = next - daysFromCivil(t_.year, t_.month, 1);
    if (field_ == 0) t_.day = wrap(t_.day, 1, length);
    t_.day = std::min(t_.day, length);
  }

  LocalTime t_;
  int field_ = 0;
};

// ---- Wi-Fi, to set the clock ----

class WifiScreen : public ListScreen {
 public:
  using ListScreen::ListScreen;
  TextMode textMode() const override { return state_ == State::Password ? TextMode::Raw : TextMode::None; }

  void tick() override {
    if (state_ == State::Start) {
      state_ = State::Scanning;
      app.show();
      networks_ = app.platform.wifiScan();
      state_ = State::List;
      app.redraw();
    }
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "Set clock over Wi-Fi");
    if (state_ == State::Start || state_ == State::Scanning) {
      c.text(F9B, "Looking for networks…", 120, 66, app.colors.text2, Align::Center);
    } else if (state_ == State::Connecting) {
      c.text(F9B, "Connecting…", 120, 66, app.colors.text2, Align::Center);
    } else if (state_ == State::Password) {
      c.textFit(F7, "Password for " + ssid_, 8, 34, app.colors.text2, 224);
      drawField(app, field_.text, "", 6, 40, 228, 18);
      int y = 76;
      for (const auto& l : c.wrap(F6, "The password stays on this device, not on the SD card.", 224))
        c.text(F6, l, 8, y + 2, app.colors.text2), y += 12;
      drawHints(app, {{"ok", "connect"}, {"del", "erase"}, {"`", "back"}});
    } else {
      const int visible = 5, count = int(networks_.size());
      first_ = scrollFor(selected_, first_, visible, count);
      for (int row = 0; row < visible && first_ + row < count; row++) {
        int i = first_ + row, y = 19 + row * 19;
        bool on = i == selected_;
        if (on) c.round(6, y, 228, 18, 4, app.colors.tint);
        c.textFit(F9B, networks_[i], 12, y + 12, on ? app.colors.onTint : app.colors.text, 214);
      }
      if (!count) c.text(F9B, "No networks found", 120, 60, app.colors.text2, Align::Center);
      drawScrollMarks(app, first_, visible, count, 20, 112);
      drawHints(app, {{"; .", "move"}, {"ok", "choose"}, {"R", "rescan"}, {"`", "back"}});
    }
  }

  Guide guide() override {
    if (state_ == State::Password)
      return {"Password", {{"a-z", "type"}, {"ok", "connect"}, {"del", "erase"}, {"`", "back"}}};
    if (state_ == State::List) return {"Wi-Fi", {{"; .", "choose"}, {"ok", "join"}, {"R", "rescan"}, {"`", "back"}}};
    return {"Wi-Fi", {{"`", "back"}}};
  }

  void key(const KeyEvent& e) override {
    if (state_ == State::Password) {
      if (e.key == Key::Back) state_ = State::List;
      else if (e.key == Key::Ok) connect(field_.text);
      else {
        field_.limit = 63;
        field_.key(e);
      }
      return;
    }
    if (move(e, int(networks_.size()))) return;
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Char && e.ch == 'r') state_ = State::Start;
    else if (e.key == Key::Ok && selected_ < int(networks_.size())) {
      ssid_ = networks_[selected_];
      // The saved network connects with its saved password.
      if (ssid_ == app.platform.wifiNetwork()) connect("");
      else state_ = State::Password;
    }
  }

 private:
  enum class State { Start, Scanning, List, Password, Connecting };

  void connect(const std::string& password) {
    state_ = State::Connecting;
    app.show();
    if (app.platform.wifiSync(ssid_, password)) {
      app.toast("Clock set from the network");
      app.pop();
    } else {
      app.toast("Couldn't connect. Check the password.");
      state_ = State::Password;
    }
  }

  State state_ = State::Start;
  std::vector<std::string> networks_;
  std::string ssid_;
  TextField field_;
};

void SettingsScreen::key(const KeyEvent& e) {
  if (move(e, kRows)) return;
  if (e.key == Key::Back) {
    app.pop();
    return;
  }
  int by = e.key == Key::Left ? -1 : (e.key == Key::Right || e.key == Key::Ok) ? 1 : 0;
  if (!by) return;
  Settings& s = app.store.settings;
  switch (selected_) {
    case 0:
      s.dark = !s.dark;
      break;
    case 1:
      s.sound = !s.sound;
      if (s.sound) app.platform.beep(Beep::Key);
      break;
    case 2:
      s.keyGuide = !s.keyGuide;
      break;
    case 3: {
      static const int levels[] = {40, 90, 140, 200, 255};
      int at = 0;
      while (at < 4 && levels[at] < s.brightness) at++;
      s.brightness = levels[std::max(0, std::min(4, at + by))];
      break;
    }
    case 4: {
      static const int minutes[] = {0, 1, 2, 5, 10};
      int at = 0;
      while (at < 4 && minutes[at] < s.idleMinutes) at++;
      s.idleMinutes = minutes[(at + by + 5) % 5];
      break;
    }
    case 5:
      if (e.key == Key::Ok) app.open<WifiScreen>();
      return;
    case 6:
      if (e.key == Key::Ok) app.open<ClockScreen>();
      return;
    case 7: {
      int at = 0;
      for (int i = 0; i < kZoneCount; i++)
        if (s.timeZone == kZones[i].posix) at = i;
      s.timeZone = kZones[(at + by + kZoneCount) % kZoneCount].posix;
      break;
    }
    case 8:
      if (e.key == Key::Ok) openAchievements(app);
      return;
    default:
      return;
  }
  app.store.saveSettings();
  app.applySettings();
}

// ---- Idle and messages ----

class IdleScreen : public Screen {
 public:
  explicit IdleScreen(App& app) : Screen(app) {
    const uint32_t pick = app.platform.ticks() ^ uint32_t(app.platform.now() / 1000);
    const auto& favourites = app.store.favourites;
    favourite_ = !favourites.empty();
    if (favourite_) flag_ = favourites[pick % favourites.size()].flag;
    else if (app.sd.flagCount()) flag_ = int(pick % uint32_t(app.sd.flagCount()));
  }

  void draw(Canvas& c) override {
    c.clear(kSable);
    if (flag_ >= 0) {
      drawFieldCard(app, flag_, 6, 6, 108, 100, 92, 68);
      const FlagInfo info = app.flag(flag_);
      c.textFit(F9B, info.name, 60, 122, kPaper, 108, Align::Center);
    }
    const int x = 176;
    if (app.platform.clockSet()) {
      LocalTime t = app.localNow();
      c.text(F30, clockText(t), x, 54, kPaper, Align::Center);
      c.text(F9B, shortDate(t), x, 70, kGrey500, Align::Center);
    }
    if (favourite_) c.text(F6, "A favourite", x, 100, kGrey500, Align::Center);
    c.text(F6, "Press any key", x, 122, kGrey700, Align::Center);
  }

  void key(const KeyEvent&) override {}

 private:
  int flag_ = -1;
  bool favourite_ = false;
};

class MessageScreen : public Screen {
 public:
  MessageScreen(App& app, std::string title, std::string body)
      : Screen(app), title_(std::move(title)), body_(std::move(body)) {}
  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    c.text(F13, title_, 120, 40, app.colors.text, Align::Center);
    int y = 62;
    for (const auto& l : c.wrap(F9B, body_, 216)) c.text(F9B, l, 120, y, app.colors.text2, Align::Center), y += 12;
  }
  void key(const KeyEvent&) override {}

 private:
  std::string title_, body_;
};

}  // namespace

std::unique_ptr<Screen> makeIdle(App& app) { return std::unique_ptr<Screen>(new IdleScreen(app)); }
std::unique_ptr<Screen> makeMessage(App& app, const std::string& title, const std::string& body) {
  return std::unique_ptr<Screen>(new MessageScreen(app, title, body));
}
void openSettings(App& app) { app.open<SettingsScreen>(); }

}  // namespace fh

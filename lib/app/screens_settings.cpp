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
    const int battery = app.platform.battery();
    drawTitle(app, "Settings", battery >= 0 ? "Battery " + std::to_string(battery) + "%" : "");
    Settings& s = app.store.settings;
    std::string zone = s.timeZone;
    for (const auto& z : kZones)
      if (s.timeZone == z.posix) zone = z.name;
    std::string network = app.platform.wifiNetwork();
    LocalTime t = app.localNow();
    std::pair<std::string, std::string> rows[] = {
        {"Appearance", s.dark ? "Dark" : "Light"},
        {"Sound", s.sound ? "On" : "Off"},
        {"Key hints", s.keyHints ? "On" : "Off"},
        {"Brightness", std::to_string((s.brightness * 100 + 127) / 255) + "%"},
        {"Idle screen", s.idleMinutes ? "after " + std::to_string(s.idleMinutes) + " min" : "Off"},
        {"Wi-Fi clock", network.empty() ? "" : network},
        {"Set clock", app.platform.clockSet() ? shortDate(t) + " " + clockText(t) : "not set"},
        {"Time zone", zone},
        {"Flag data", "version " + app.sd.source()},
    };
    const int visible = (app.bottom() - 41) / 33, count = kRows;
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      const int i = first_ + row, y = 41 + row * 33;
      const bool on = i == selected_;
      drawRow(app, y, 32, on);
      const int w = c.textFit(F17B, rows[i].first, 12, y + 22, on ? app.colors.onTint : app.colors.text, 180);
      c.textFit(F15, rows[i].second, 308, y + 21, on ? app.colors.onTint : app.colors.text2, 284 - w, Align::Right);
    }
    drawScrollMarks(app, first_, visible, count, 42, app.bottom() - 6);
  }

  void key(const KeyEvent& e) override;
  std::vector<Hint> hints() override { return {{"; .", "choose"}, {"ok", "change"}, {", /", "adjust"}, {"`", "back"}}; }

 private:
  static constexpr int kRows = 9;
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
    const int xs[] = {6, 64, 130, 203, 261};
    const int ws[] = {53, 61, 68, 53, 53};
    for (int i = 0; i < 5; i++) {
      const bool on = i == field_;
      c.text(F14, labels[i], xs[i] + ws[i] / 2, 66, app.colors.text2, Align::Center);
      c.round(xs[i], 74, ws[i], 50, 9, on ? app.colors.tint : app.colors.card);
      c.text(F19B, values[i], xs[i] + ws[i] / 2, 106, on ? app.colors.onTint : app.colors.text, Align::Center);
    }
    c.text(F22, shortDate(t_), 160, 165, app.colors.text, Align::Center);
  }

  std::vector<Hint> hints() override { return {{", /", "field"}, {"; .", "change"}, {"ok", "set"}, {"`", "back"}}; }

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
    drawTitle(app, state_ == State::Password ? "Wi-Fi password" : "Set clock over Wi-Fi");
    if (state_ == State::Start || state_ == State::Scanning) {
      c.text(F19B, "Looking for networks…", 160, 122, app.colors.text2, Align::Center);
    } else if (state_ == State::Connecting) {
      c.text(F19B, "Connecting…", 160, 122, app.colors.text2, Align::Center);
    } else if (state_ == State::Password) {
      c.textFit(F15B, "For " + ssid_, 12, 58, app.colors.text2, 296);
      drawField(app, field_.text, "", 6, 66, 308, 38);
      int y = 130;
      for (const auto& l : c.wrap(F15, "The password stays on this device, not on the SD card.", 290))
        c.text(F15, l, 12, y, app.colors.text2), y += 22;
    } else {
      const int visible = (app.bottom() - 42 + 2) / 44, count = int(networks_.size());
      first_ = scrollFor(selected_, first_, visible, count);
      for (int row = 0; row < visible && first_ + row < count; row++) {
        const int i = first_ + row, y = 42 + row * 44;
        const bool on = i == selected_;
        drawRow(app, y, 42, on);
        c.textFit(F19B, networks_[i], 12, y + 28, on ? app.colors.onTint : app.colors.text, 296);
      }
      if (!count) c.text(F19B, "No networks found", 160, 122, app.colors.text2, Align::Center);
      drawScrollMarks(app, first_, visible, count, 44, app.bottom() - 4);
    }
  }

  std::vector<Hint> hints() override {
    if (state_ == State::Password) return {{"a-z", "type"}, {"ok", "connect"}, {"del", "erase"}, {"`", "back"}};
    if (state_ == State::List) return {{"; .", "choose"}, {"ok", "join"}, {"R", "rescan"}, {"`", "back"}};
    return {{"`", "back"}};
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
      s.keyHints = !s.keyHints;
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
    default:
      return;
  }
  app.store.saveSettings();
  app.applySettings();
}

// ---- Idle and messages ----

/** The flag's main colour, exactly as the flag has it: the commonest strong colour in its
 *  picture. A flag with no strong colour gets its commonest one. */
uint16_t vividMainColour(App& app, int flag, bool& darkInk) {
  struct Bin {
    uint32_t n = 0, r = 0, g = 0, b = 0;
  };
  std::vector<Bin> bins(512);
  const FlagInfo info = app.flag(flag);
  const std::vector<uint8_t>& bytes = app.pixels(flag, kTiny);
  const size_t count = std::min(bytes.size() / 2, size_t(info.w[kTiny]) * info.h[kTiny]);
  for (size_t i = 0; i < count; i++) {
    const uint16_t c = uint16_t((bytes[i * 2] << 8) | bytes[i * 2 + 1]);
    if (info.shaped && c == 0xF81F) continue;
    const int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    Bin& bin = bins[(r >> 5) << 6 | (g >> 5) << 3 | (b >> 5)];
    bin.n++, bin.r += r, bin.g += g, bin.b += b;
  }
  auto saturation = [](const Bin& bin) {
    const int r = int(bin.r / bin.n), g = int(bin.g / bin.n), b = int(bin.b / bin.n);
    const int hi = std::max({r, g, b}), lo = std::min({r, g, b});
    return hi ? (hi - lo) * 100 / hi : 0;
  };
  int best = -1;
  for (int pass = 0; pass < 2 && best < 0; pass++) {
    for (int i = 0; i < 512; i++) {
      if (!bins[i].n) continue;
      if (pass == 0 && (saturation(bins[i]) < 45 || bins[i].g + bins[i].r + bins[i].b < bins[i].n * 120)) continue;
      if (best < 0 || bins[i].n > bins[best].n) best = i;
    }
  }
  // The flag's own colour: the exact shade that fills most of that colour's area.
  uint16_t shade = 0xFFFF;
  if (best >= 0) {
    std::vector<std::pair<uint16_t, int>> shades;
    for (size_t i = 0; i < count; i++) {
      const uint16_t c = uint16_t((bytes[i * 2] << 8) | bytes[i * 2 + 1]);
      if (info.shaped && c == 0xF81F) continue;
      const int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
      if (((r >> 5) << 6 | (g >> 5) << 3 | (b >> 5)) != best) continue;
      auto at = std::find_if(shades.begin(), shades.end(), [&](const std::pair<uint16_t, int>& s) { return s.first == c; });
      if (at == shades.end()) shades.emplace_back(c, 1);
      else at->second++;
    }
    int most = 0;
    for (const auto& s : shades)
      if (s.second > most) most = s.second, shade = s.first;
  }
  const int ri = ((shade >> 11) & 31) * 255 / 31, gi = ((shade >> 5) & 63) * 255 / 63, bi = (shade & 31) * 255 / 31;
  // Dark ink on a light colour, white on a dark one.
  darkInk = (ri * 299 + gi * 587 + bi * 114) / 1000 > 140;
  return shade;
}

class IdleScreen : public Screen {
 public:
  explicit IdleScreen(App& app) : Screen(app) {
    const uint32_t pick = app.platform.ticks() ^ uint32_t(app.platform.now() / 1000);
    const auto& favourites = app.store.favourites;
    favourite_ = !favourites.empty();
    if (favourite_) flag_ = favourites[pick % favourites.size()].flag;
    else if (app.sd.flagCount()) flag_ = int(pick % uint32_t(app.sd.flagCount()));
    bool dark = false;
    if (flag_ >= 0) background_ = vividMainColour(app, flag_, dark);
    ink_ = dark ? rgb(0x000000) : rgb(0xFFFFFF);
  }

  void draw(Canvas& c) override {
    c.clear(background_);
    if (flag_ >= 0) {
      app.drawFlag(flag_, 8, 36, 150, 136, 3, rgb(0xFFFFFF));
      const std::string& name = app.flag(flag_).name;
      const Font& font = c.width(F22, name) <= 152 ? F22 : F17B;
      c.textFit(font, name, 83, 204, ink_, 152, Align::Center);
    }
    constexpr int x = 239;
    if (app.platform.clockSet()) {
      const LocalTime t = app.localNow();
      c.text(F50, clockText(t), x, 96, ink_, Align::Center);
      c.text(F19B, shortDate(t), x, 123, ink_, Align::Center);
    }
    if (favourite_) c.text(F15B, "A favourite", x, 160, ink_, Align::Center);
    c.text(F15, "Press any key", x, 181, ink_, Align::Center);
  }

  void key(const KeyEvent&) override {}

 private:
  int flag_ = -1;
  bool favourite_ = false;
  uint16_t background_ = kSable, ink_ = kPaper;
};

class MessageScreen : public Screen {
 public:
  MessageScreen(App& app, std::string title, std::string body)
      : Screen(app), title_(std::move(title)), body_(std::move(body)) {}
  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    c.text(F26, title_, 160, 89, app.colors.text, Align::Center);
    // The first sentence says what's wrong; the rest, what to do about it.
    const size_t stop = body_.find(". ");
    const std::string problem = stop == std::string::npos ? body_ : body_.substr(0, stop + 1);
    int y = 121;
    for (const auto& l : c.wrap(F19B, problem, 296)) c.text(F19B, l, 160, y, app.colors.text, Align::Center), y += 24;
    y += 7;
    if (stop != std::string::npos)
      for (const auto& l : c.wrap(F17B, body_.substr(stop + 2), 290))
        c.text(F17B, l, 160, y, app.colors.text2, Align::Center), y += 22;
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

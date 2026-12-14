// Today, the daily challenge, settings, the clock, Wi-Fi, niches and the idle screen.
#include <algorithm>
#include <cstdio>

#include "screens.h"
#include "screens_play.h"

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

// ---- Today ----

class TodayScreen : public Screen {
 public:
  explicit TodayScreen(App& app) : Screen(app) { resume(); }
  int tab() const override { return 0; }

  void resume() override {
    day_ = app.today();
    DailyFlag d = app.sd.flagOfTheDay(day_);
    flag_ = d.flag;
    pack_ = d.pack;
    region_ = d.region;
    info_ = app.sd.flag(flag_);
    if (pack_ >= 0) {
      app.sd.region(pack_, region_, place_);
    }
    feedLoaded_ = false;
  }

  void tick() override {
    if (app.today() != day_) {
      resume();
      app.redraw();
    }
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    if (page_ == 0) drawDay(c);
    else drawFeed(c);
    drawTabBar(app, 0);
  }

  void key(const KeyEvent& e) override {
    if (page_ == 1) {
      keyFeed(e);
      return;
    }
    if (e.key == Key::Down) {
      page_ = 1;
      selected_ = 0;
      loadFeed();
    } else if (e.key == Key::Left) {
      onCard_ = true;
    } else if (e.key == Key::Right) {
      onCard_ = false;
    } else if (e.key == Key::Ok) {
      if (onCard_) openFlag(app, pack_, region_);
      else openDaily(app);
    } else if (e.key == Key::Char && e.ch == 'f' && pack_ >= 0) {
      if (app.store.toggleFavourite(pack_, place_)) app.checkAchievements();
    } else if (e.key == Key::Char && e.ch == 's') {
      app.sharePicture("today-" + std::to_string(day_));
    } else if (e.key == Key::Back) {
      onCard_ = false;
    }
  }

 private:
  void drawDay(Canvas& c) {
    c.text(F13, "Today", 7, 15, app.colors.text);
    bool set = app.platform.clockSet();
    Streak streak = app.store.streak(day_);
    std::string pill = std::to_string(streak.current) + "-day streak";
    int w = pillWidth(app, pill, F7B, 5);
    bool lit = streak.current > 0;
    c.round(234 - w, 3, w, 15, 7, lit ? app.colors.tint : app.colors.fill);
    c.text(F7B, pill, 234 - w / 2, 14, lit ? app.colors.onTint : app.colors.text2, Align::Center);
    std::string date = set ? shortDate(app.localNow()) : "No clock";
    c.text(F7, date, 230 - w, 14, set ? app.colors.text2 : app.colors.danger, Align::Right);

    // The flag of the day on its colour field.
    if (onCard_) c.round(4, 18, 101, 98, 7, app.colors.tint);
    drawFieldCard(app, flag_, 6, 20, 97, 94, 80, 46, 40);
    if (flag_ >= 0) {
      uint16_t ink = fieldInk(app, flag_);
      drawTag(app, levelTitleUpper(info_.level()), ink, info_.tone, 99, 23);
      if (info_.rank > 0) c.text(F7B, flagNumber(info_.rank), 54, 108, ink, Align::Center);
    }

    const int x = 109, width = 126;
    int used = drawFlagName(app, info_.name, x, 19, width, app.colors.text);
    if (pack_ >= 0 && used <= 17) {
      const PackInfo& pack = app.sd.pack(pack_);
      c.textFit(F7, pack.kind + (pack.country.empty() ? "" : " · " + pack.country), x, 47, app.colors.text2, width);
    }
    c.text(F9B, "Depth " + std::to_string(info_.depth()), x, 66, app.colors.text);
    drawLadder(app, 185, 60, info_.level(), 8, app.colors.text, app.colors.fill);

    bool favourite = pack_ >= 0 && app.store.isFavourite(app.sd.pack(pack_).id, place_.id);
    c.card(x, 70, 62, 15, 7, app.colors.card, app.colors.separator);
    drawHeart(app, x + 7, 74, favourite, favourite ? app.colors.danger : app.colors.text);
    c.text(F7B, "F Fave", x + 18, 82, app.colors.text);
    c.card(x + 65, 70, 61, 15, 7, app.colors.card, app.colors.separator);
    c.text(F7B, "S Share", x + 95, 82, app.colors.text, Align::Center);

    uint16_t fill = onCard_ ? app.colors.card : app.colors.tint, ink = onCard_ ? app.colors.text : app.colors.onTint;
    c.round(x, 87, width, 15, 7, fill);
    drawPlay(app, x + 8, 90, ink);
    c.textFit(F7B, "Daily challenge", x + 19, 98, ink, 104);
    c.text(F6, "0 Settings · . More", x + width / 2, 113, app.colors.text2, Align::Center);
  }

  static std::string levelTitleUpper(int level) {
    std::string out = levelTitle(level);
    for (auto& ch : out) ch = char(toupper(static_cast<unsigned char>(ch)));
    return out;
  }

  std::vector<std::string> chosenNiches() const {
    return app.store.settings.nichesChosen ? app.store.settings.niches : defaultNiches();
  }

  void loadFeed() {
    if (feedLoaded_) return;
    auto chosen = chosenNiches();
    std::vector<int> packs;
    for (int i = 0; i < app.sd.packCount(); i++) {
      const PackInfo& p = app.sd.pack(i);
      for (const auto& n : packNiches(p.id, p.section, p.tag))
        if (std::find(chosen.begin(), chosen.end(), n) != chosen.end()) {
          packs.push_back(i);
          break;
        }
    }
    feed_ = nicheFeed(app.sd.flagsInPacks(packs), day_);
    feedLoaded_ = true;
  }

  void drawFeed(Canvas& c) {
    c.text(F11B, "From your niches", 7, 14, app.colors.text);
    drawPill(app, 233 - pillWidth(app, "N · Choose"), 4, "N · Choose", false);
    loadFeed();
    if (feed_.empty()) {
      int y = 50;
      for (const auto& l : c.wrap(F7, "Pick some niches to get a few of their flags here every day.", 200))
        c.text(F7, l, 120, y, app.colors.text2, Align::Center), y += 10;
      return;
    }
    for (int i = 0; i < int(feed_.size()) && i < 8; i++) {
      int x = 6 + (i % 4) * 58, y = 20 + (i / 4) * 41;
      if (i == selected_) c.round(x, y, 56, 38, 4, app.colors.tint);
      app.drawFlag(feed_[i], x + 5, y + 3, 46, 30);
    }
    c.textFit(F7B, app.flag(feed_[selected_]).name, 120, 111, app.colors.text, 228, Align::Center);
  }

  void keyFeed(const KeyEvent& e) {
    int n = std::min(8, int(feed_.size()));
    if (e.key == Key::Back) page_ = 0;
    else if (e.key == Key::Up) {
      if (selected_ >= 4) selected_ -= 4;
      else page_ = 0;
    } else if (e.key == Key::Down && selected_ + 4 < n) selected_ += 4;
    else if (e.key == Key::Right && n) selected_ = (selected_ + 1) % n;
    else if (e.key == Key::Left && n) selected_ = (selected_ + n - 1) % n;
    else if (e.key == Key::Ok && n) openFlagByImage(app, feed_[selected_]);
    else if (e.key == Key::Char && e.ch == 'n') openNiches(app);
  }

  int day_ = 0, flag_ = -1, pack_ = -1, region_ = -1, page_ = 0, selected_ = 0;
  bool onCard_ = false, feedLoaded_ = false;
  FlagInfo info_;
  Region place_;
  std::vector<int> feed_;
};

// ---- The daily challenge ----

class DailyScreen : public Screen {
 public:
  using Screen::Screen;

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    int today = app.today();
    auto results = app.store.dailyResults();
    int depth = dailyDepth(results, today);
    Streak streak = app.store.streak(today);
    const Session* done = nullptr;
    for (const auto& s : app.store.sessions)
      if (s.isDaily && s.day == today && s.isHard == hard_) {
        done = &s;
        break;
      }

    c.text(F11B, "Daily challenge", 7, 14, app.colors.text);
    drawLevelTag(app, levelForScore(hard_ ? hardDepth(depth) : depth), 233, 4);

    // Normal or Hard.
    c.round(6, 19, 228, 14, 7, app.colors.fill);
    c.round(hard_ ? 120 : 8, 20, 112, 12, 6, app.colors.card);
    c.text(F7B, "Normal", 64, 30, app.colors.text, Align::Center);
    c.text(F7B, "Hard", 176, 30, app.colors.text, Align::Center);

    // The streak.
    c.text(F16, std::to_string(streak.current), 8, 54, app.colors.text);
    int w = c.width(F16, std::to_string(streak.current));
    c.text(F7, "day streak", 11 + w, 45, app.colors.text2);
    c.text(F6, "Best " + std::to_string(streak.longest), 11 + w, 57, app.colors.text2);
    std::set<int> days = app.store.practiceDays();
    for (int i = 0; i < 7; i++) {
      int day = today - 6 + i, x = 104 + i * 19;
      static const char* const letters = "SMTWTFS";
      c.round(x, 38, 11, 11, 5, days.count(day) ? app.colors.tint : app.colors.fill);
      if (days.count(day)) drawTick(app, x + 2, 41, app.colors.onTint);
      c.text(i == 6 ? F6B : F6, std::string(1, letters[weekday(day)]), x + 5, 59, i == 6 ? app.colors.text : app.colors.text2, Align::Center);
    }

    static const int milestones[] = {3, 7, 14, 30, 50, 100, 200, 365, 500, 1000};
    std::string status;
    if (streak.practisedToday) {
      status = "Safe today. Legendary.";
      for (int m : milestones)
        if (m > streak.current) {
          int more = m - streak.current;
          status = "Safe today. " + std::to_string(more) + " day" + (more == 1 ? "" : "s") + " to a " +
                   std::to_string(m) + "-day streak.";
          break;
        }
    } else {
      status = streak.current > 0 ? "Play today to keep your streak." : "Play today to start a streak.";
    }
    c.textFit(F7, status, 120, 72, app.colors.text, 228, Align::Center);

    std::string level = hard_ ? "20 deeper than your level, all typed. Keeps your streak."
                              : std::string("Level: ") + levelTitle(levelForScore(depth)) + " · depth " +
                                    std::to_string(depth) + ". Score well to go deeper.";
    int y = 85;
    for (const auto& l : c.wrap(F6, level, 228)) c.text(F6, l, 120, y, app.colors.text2, Align::Center), y += 11;

    static const char* const modes[] = {"Name the Flag", "Pick the Flag", "Type the Name"};
    std::string button = done ? std::string(hard_ ? "Hard done: " : "Done: ") + std::to_string(done->correct) + " / " +
                                    std::to_string(done->total) + ". Back tomorrow!"
                              : std::string("ok · Play ") + (hard_ ? "Type the Name" : modes[((today % 3) + 3) % 3]);
    int bw = std::min(224, pillWidth(app, button, F7B, 10));
    c.round(120 - bw / 2, 101, bw, 15, 7, done ? app.colors.fill : app.colors.tint);
    c.textFit(F7B, button, 120, 112, done ? app.colors.text2 : app.colors.onTint, bw - 8, Align::Center);
    done_ = done != nullptr;
    drawHints(app, {{", /", "normal or hard"}, {"ok", "play"}, {"`", "back"}});
  }

  void key(const KeyEvent& e) override {
    if (e.key == Key::Back) app.pop();
    else if (e.key == Key::Left) hard_ = false;
    else if (e.key == Key::Right) hard_ = true;
    else if (e.key == Key::Ok && !done_) {
      if (!app.platform.clockSet()) app.toast("Set the clock first: 0 on Today");
      else openDailyQuiz(app, hard_);
    }
  }

 private:
  bool hard_ = false, done_ = false;
};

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
        {"Brightness", std::to_string((s.brightness * 100 + 127) / 255) + "%"},
        {"Idle screen", s.idleMinutes ? "after " + std::to_string(s.idleMinutes) + " min" : "Off"},
        {"Wi-Fi clock", network.empty() ? "" : network},
        {"Set clock", app.platform.clockSet() ? shortDate(t) + " " + clockText(t) : "not set"},
        {"Time zone", zone},
        {"Niches", std::to_string((s.nichesChosen ? s.niches : defaultNiches()).size()) + " chosen"},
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

// ---- Niches ----

class NicheScreen : public ListScreen {
 public:
  explicit NicheScreen(App& app) : ListScreen(app) {
    chosen_ = app.store.settings.nichesChosen ? app.store.settings.niches : defaultNiches();
  }

  void draw(Canvas& c) override {
    c.clear(app.colors.background);
    drawTitle(app, "Your niches");
    const int visible = 6, count = int(niches().size());
    first_ = scrollFor(selected_, first_, visible, count);
    for (int row = 0; row < visible && first_ + row < count; row++) {
      int i = first_ + row, y = 19 + row * 16;
      bool on = i == selected_, picked = std::find(chosen_.begin(), chosen_.end(), niches()[i].id) != chosen_.end();
      if (on) c.round(6, y, 228, 15, 4, app.colors.tint);
      uint16_t text = on ? app.colors.onTint : app.colors.text;
      c.card(11, y + 3, 9, 9, 2, picked ? app.colors.ink : app.colors.card, app.colors.text3);
      if (picked) drawTick(app, 12, y + 4, app.colors.onInk);
      c.textFit(F9B, niches()[i].title, 25, y + 11, text, 200);
    }
    drawScrollMarks(app, first_, visible, count, 20, 114);
    drawHints(app, {{"; .", "move"}, {"ok", "choose"}, {"`", "done"}});
  }

  void key(const KeyEvent& e) override {
    if (move(e, int(niches().size()))) return;
    if (e.key == Key::Back) {
      app.pop();
    } else if (e.key == Key::Ok) {
      std::string id = niches()[selected_].id;
      auto found = std::find(chosen_.begin(), chosen_.end(), id);
      if (found == chosen_.end()) chosen_.push_back(id);
      else chosen_.erase(found);
      app.store.settings.niches = chosen_;
      app.store.settings.nichesChosen = true;
      app.store.saveSettings();
    }
  }

 private:
  std::vector<std::string> chosen_;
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
    case 2: {
      static const int levels[] = {40, 90, 140, 200, 255};
      int at = 0;
      while (at < 4 && levels[at] < s.brightness) at++;
      s.brightness = levels[std::max(0, std::min(4, at + by))];
      break;
    }
    case 3: {
      static const int minutes[] = {0, 1, 2, 5, 10};
      int at = 0;
      while (at < 4 && minutes[at] < s.idleMinutes) at++;
      s.idleMinutes = minutes[(at + by + 5) % 5];
      break;
    }
    case 4:
      if (e.key == Key::Ok) app.open<WifiScreen>();
      return;
    case 5:
      if (e.key == Key::Ok) app.open<ClockScreen>();
      return;
    case 6: {
      int at = 0;
      for (int i = 0; i < kZoneCount; i++)
        if (s.timeZone == kZones[i].posix) at = i;
      s.timeZone = kZones[(at + by + kZoneCount) % kZoneCount].posix;
      break;
    }
    case 7:
      if (e.key == Key::Ok) openNiches(app);
      return;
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
  explicit IdleScreen(App& app) : Screen(app) {}

  void draw(Canvas& c) override {
    int today = app.today();
    DailyFlag d = app.sd.flagOfTheDay(today);
    c.clear(kSable);
    if (d.flag >= 0) {
      drawFieldCard(app, d.flag, 6, 6, 108, 100, 92, 68);
      const FlagInfo info = app.flag(d.flag);
      c.textFit(F9B, info.name, 60, 122, kPaper, 108, Align::Center);
    }
    const int x = 176;
    if (app.platform.clockSet()) {
      LocalTime t = app.localNow();
      c.text(F30, clockText(t), x, 46, kPaper, Align::Center);
      c.text(F9B, shortDate(t), x, 62, kGrey500, Align::Center);
      Streak streak = app.store.streak(today);
      std::string pill = std::to_string(streak.current) + "-day streak";
      int w = pillWidth(app, pill, F7B, 8);
      c.round(x - w / 2, 74, w, 13, 6, streak.current ? kOr : kGrey700);
      c.text(F7B, pill, x, 83, streak.current ? kSable : kPaper, Align::Center);
      c.text(F6, streak.practisedToday ? "Safe for today" : "Play today to keep it", x, 100, kGrey500, Align::Center);
    }
    c.text(F6, "Press any key", x, 122, kGrey700, Align::Center);
  }

  void key(const KeyEvent&) override {}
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

std::unique_ptr<Screen> makeTodayTab(App& app) { return std::unique_ptr<Screen>(new TodayScreen(app)); }
std::unique_ptr<Screen> makeIdle(App& app) { return std::unique_ptr<Screen>(new IdleScreen(app)); }
std::unique_ptr<Screen> makeMessage(App& app, const std::string& title, const std::string& body) {
  return std::unique_ptr<Screen>(new MessageScreen(app, title, body));
}
void openSettings(App& app) { app.open<SettingsScreen>(); }
void openDaily(App& app) { app.open<DailyScreen>(); }
void openNiches(App& app) { app.open<NicheScreen>(); }

}  // namespace fh

// Flag Hunter Mini on the M5Stack Cardputer ADV: the hardware side of fh::Platform, the
// keyboard, and a few commands over USB serial for testing and filling the card
// (tools/device.py).
//
// The app's headers come first: Arduino.h defines macros (round, abs) that would break them.
#include "app.h"
#include "bigscreen.h"
#include "screens.h"

#include <LittleFS.h>
#include <M5Cardputer.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_rom_crc.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>

#include <algorithm>
#include <vector>

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

constexpr int kSdSck = 40, kSdMiso = 39, kSdMosi = 14, kSdCs = 12;
constexpr time_t kEarliest = 1735689600;  // 2025-01-01: before this the clock was never set

bool cardMounted = false;

struct DevicePlatform : fh::Platform {
  // The card's files stay open between reads: opening one costs more than reading it.
  struct Open {
    std::string path;
    File file;
    uint32_t used = 0;
  };
  Open open[4];  // each open file holds a few KB of memory, and there is no PSRAM
  uint32_t uses = 0;
  std::string zone = "UTC0";

  void closeFiles() {
    for (auto& o : open) {
      if (o.file) o.file.close();
      o.path.clear();
    }
  }

  File* cached(const std::string& path) {
    Open* oldest = &open[0];
    for (auto& o : open) {
      if (o.path == path) {
        o.used = ++uses;
        return &o.file;
      }
      if (o.used < oldest->used) oldest = &o;
    }
    if (oldest->file) oldest->file.close();
    oldest->path.clear();
    oldest->file = SD.open(("/fh/" + path).c_str(), FILE_READ);
    if (!oldest->file) return nullptr;
    oldest->file.setBufferSize(512);  // flags are read in one go, past the buffer
    oldest->path = path;
    oldest->used = ++uses;
    return &oldest->file;
  }

  bool sdRead(const std::string& path, uint32_t offset, void* into, uint32_t length) override {
    if (!cardMounted) return false;
    File* file = cached(path);
    if (!file || offset + length > file->size() || !file->seek(offset)) return false;
    return file->read(static_cast<uint8_t*>(into), length) == length;
  }

  bool sdWrite(const std::string& path, const std::string& data, bool append) override {
    if (!cardMounted) return false;
    closeFiles();
    std::string full = "/fh/" + path;
    size_t slash = full.rfind('/');
    if (slash > 3) SD.mkdir(full.substr(0, slash).c_str());
    File file = SD.open(full.c_str(), append ? FILE_APPEND : FILE_WRITE);
    if (!file) return false;
    bool ok = file.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
    file.close();
    return ok;
  }

  std::string load(const std::string& name) override {
    std::string path = "/" + name;
    File file = LittleFS.open(path.c_str(), FILE_READ);  // asking whether it exists first costs 20 ms more
    if (!file) return "";
    std::string out(file.size(), '\0');
    if (!out.empty() && file.read(reinterpret_cast<uint8_t*>(&out[0]), out.size()) != out.size()) out.clear();
    file.close();
    return out;
  }

  // Written beside the old file, then swapped in, so a power cut never leaves half a file.
  bool save(const std::string& name, const std::string& data) override {
    std::string path = "/" + name, fresh = path + ".new";
    File file = LittleFS.open(fresh.c_str(), FILE_WRITE);
    if (!file) return false;
    bool ok = file.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
    file.close();
    return ok && LittleFS.rename(fresh.c_str(), path.c_str());
  }

  void remove(const std::string& name) override {
    std::string path = "/" + name;
    if (LittleFS.exists(path.c_str())) LittleFS.remove(path.c_str());
  }

  // The Cardputer forgets the time whenever it is switched off. Time still has to pass for
  // review dates, so with no clock each switch-on counts as one day after the last one.
  int64_t sessionStart = int64_t(kEarliest) * 1000;

  void startSession() {
    const std::string saved = load("lasttime");
    int64_t last = saved.empty() ? 0 : std::atoll(saved.c_str());
    sessionStart = std::max(last, int64_t(kEarliest) * 1000) + 86400000;
    save("lasttime", std::to_string(sessionStart));
  }

  int64_t now() override {
    if (!clockSet()) return sessionStart + millis();
    timeval tv;
    gettimeofday(&tv, nullptr);
    return int64_t(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
  }
  uint32_t ticks() override { return millis(); }
  bool clockSet() override { return time(nullptr) >= kEarliest; }

  fh::LocalTime localTime(int64_t ms) override {
    time_t seconds = time_t(ms / 1000);
    tm parts;
    localtime_r(&seconds, &parts);
    fh::LocalTime t;
    t.year = parts.tm_year + 1900;
    t.month = parts.tm_mon + 1;
    t.day = parts.tm_mday;
    t.hour = parts.tm_hour;
    t.minute = parts.tm_min;
    return t;
  }

  void setClock(const fh::LocalTime& local) override {
    tm parts = {};
    parts.tm_year = local.year - 1900;
    parts.tm_mon = local.month - 1;
    parts.tm_mday = local.day;
    parts.tm_hour = local.hour;
    parts.tm_min = local.minute;
    parts.tm_isdst = -1;
    setEpoch(mktime(&parts));
  }

  void setEpoch(time_t seconds) {
    timeval tv = {seconds, 0};
    settimeofday(&tv, nullptr);
    rememberTime();
  }

  /** The real time, kept so that the days counted without a clock carry on from it. */
  void rememberTime() {
    if (clockSet()) save("lasttime", std::to_string(int64_t(time(nullptr)) * 1000));
  }

  void setTimeZone(const std::string& posix) override {
    zone = posix;
    setenv("TZ", zone.c_str(), 1);
    tzset();
  }

  // G0 makes the small screen a shrunken copy of the big one, in case the big one is
  // unplugged; that lasts until the next restart.
  bool mirror = false, smallOn = true;
  int light = 100;

  void present(const uint16_t* rows, int top, int count) override {
    bigscreen::show(rows, top, count);
    if (mirror) copyToSmall(rows, top, count);
  }

  // 320x240 into 180x135 in the middle of the small screen: 16 pixels become 9, each the
  // average of two by two of those it covers.
  void copyToSmall(const uint16_t* rows, int top, int count) {
    static uint16_t line[180];
    for (int y = 0; y < count * 9 / 16; y++) {
      const int from = y * 16 / 9;
      const uint16_t* a = rows + from * fh::kWidth;
      const uint16_t* b = rows + std::min(from + 1, count - 1) * fh::kWidth;
      for (int x = 0; x < 180; x++) {
        const int sx = x * 16 / 9;
        // Dropping each colour's lowest bits lets four pixels be added without spilling.
        auto quarter = [](uint16_t c) { return uint16_t((c & 0xE79C) >> 2); };
        line[x] = quarter(a[sx]) + quarter(a[sx + 1]) + quarter(b[sx]) + quarter(b[sx + 1]);
      }
      M5Cardputer.Display.pushImage(30, top * 9 / 16 + y, 180, 1, reinterpret_cast<const lgfx::rgb565_t*>(line));
    }
  }

  void toggleMirror() {
    mirror = !mirror;
    M5Cardputer.Display.fillScreen(TFT_BLACK);
    lightSmall();
  }

  void lightSmall() { M5Cardputer.Display.setBrightness(mirror || smallOn ? light : 0); }

  // Its own screen shows the score, the battery and the keys, unless it is mirroring.
  void presentSmall(const uint16_t* rows, int top, int count) override {
    if (mirror) return;
    for (int y = 0; y < count; y++)
      M5Cardputer.Display.pushImage(0, top + y, 240, 1, reinterpret_cast<const lgfx::rgb565_t*>(rows + y * fh::kWidth));
  }

  void smallPower(bool on) override {
    smallOn = on;
    lightSmall();
  }

  void tone(float frequency, int ms, bool first) { M5Cardputer.Speaker.tone(frequency, ms, 0, first); }

  void beep(fh::Beep kind) override {
    switch (kind) {
      case fh::Beep::Key:
        tone(2000, 12, true);
        break;
      case fh::Beep::Correct:
        tone(1319, 60, true);
        tone(1760, 90, false);
        break;
      case fh::Beep::Wrong:
        tone(220, 160, true);
        break;
      case fh::Beep::Done:
        tone(1047, 80, true);
        tone(1319, 80, false);
        tone(1568, 140, false);
        break;
    }
  }

  void brightness(int level) override {
    light = level;
    lightSmall();
    bigscreen::brightness(level);
  }
  int battery() override { return M5Cardputer.Power.getBatteryLevel(); }

  // ---- Wi-Fi: only to set the clock. The password stays in the chip's own storage. ----

  std::string savedPassword(const std::string& ssid) {
    Preferences prefs;
    if (!prefs.begin("fh-wifi", true)) return "";
    std::string out;
    if (ssid == prefs.getString("ssid", "").c_str()) out = prefs.getString("pass", "").c_str();
    prefs.end();
    return out;
  }

  std::string wifiNetwork() override {
    Preferences prefs;
    if (!prefs.begin("fh-wifi", true)) return "";
    std::string out = prefs.getString("ssid", "").c_str();
    prefs.end();
    return out;
  }

  std::vector<std::string> wifiScan() override {
    syncing = false;
    WiFi.mode(WIFI_STA);
    int found = WiFi.scanNetworks();
    std::vector<std::string> names;
    for (int i = 0; i < found && names.size() < 20; i++) {
      std::string name = WiFi.SSID(i).c_str();
      if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    return names;
  }

  bool syncing = false, asked = false;
  uint32_t syncStarted = 0;

  void startSync(const std::string& ssid, const std::string& password) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), password.c_str());
    syncing = true;
    asked = false;
    syncStarted = millis();
  }

  /** Moves a sync along. 1 when the clock has just been set, -1 when it gave up, else 0. */
  int stepSync() {
    if (!syncing) return 0;
    if (!asked && WiFi.status() == WL_CONNECTED) {
      sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
      configTzTime(zone.c_str(), "pool.ntp.org", "time.google.com");
      asked = true;
    }
    bool done = asked && sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
    if (!done && millis() - syncStarted < 20000) return 0;
    syncing = false;
    if (asked) sntp_stop();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    if (done) rememberTime();
    return done ? 1 : -1;
  }

  bool wifiSync(const std::string& ssid, const std::string& password) override {
    std::string secret = password.empty() ? savedPassword(ssid) : password;
    startSync(ssid, secret);
    int result = 0;
    while (!(result = stepSync())) delay(50);
    if (result < 0) return false;
    Preferences prefs;
    if (prefs.begin("fh-wifi", false)) {
      prefs.putString("ssid", ssid.c_str());
      prefs.putString("pass", secret.c_str());
      prefs.end();
    }
    return true;
  }
};

DevicePlatform platform;
fh::App* app = nullptr;
bool touched = false;  // a key has been pressed since start

// ---- Characters the built-in fonts lack (CJK, Cyrillic) ----

int fallbackGlyph(uint32_t cp, int x, int baseline, uint16_t color, int, bool draw) {
  static const lgfx::IFont* const fonts[] = {&fonts::efontCN_10, &fonts::efontJA_10, &fonts::efontKR_10};
  static M5Canvas glyph;
  constexpr int kBox = 16, kBase = 12;
  if (cp > 0xFFFF) return 6;
  for (const lgfx::IFont* font : fonts) {
    lgfx::FontMetrics metrics;
    font->getDefaultMetric(&metrics);
    if (!font->updateFontMetric(&metrics, uint16_t(cp))) continue;
    if (draw) {
      if (!glyph.getBuffer()) {
        glyph.setColorDepth(16);
        if (!glyph.createSprite(kBox, kBox)) return metrics.x_advance;
      }
      char utf8[4] = {};
      if (cp < 0x800) {
        utf8[0] = char(0xC0 | (cp >> 6));
        utf8[1] = char(0x80 | (cp & 63));
      } else {
        utf8[0] = char(0xE0 | (cp >> 12));
        utf8[1] = char(0x80 | ((cp >> 6) & 63));
        utf8[2] = char(0x80 | (cp & 63));
      }
      glyph.fillScreen(TFT_BLACK);
      glyph.setFont(font);
      glyph.setTextColor(TFT_WHITE);
      glyph.setTextDatum(textdatum_t::baseline_left);
      glyph.drawString(utf8, 0, kBase);
      for (int gy = 0; gy < kBox; gy++)
        for (int gx = 0; gx < kBox; gx++)
          if (glyph.readPixel(gx, gy)) app->canvas.pixel(x + gx, baseline - kBase + gy, color);
    }
    return metrics.x_advance;
  }
  return 6;
}

// ---- Keyboard ----

struct Held {
  int x, y;
};
std::vector<Held> held;
fh::KeyEvent repeating;
uint32_t repeatAt = 0;

void send(const fh::KeyEvent& event) {
  touched = true;
  app->input(event);
}

void readKeyboard() {
  M5Cardputer.update();
  auto& keyboard = M5Cardputer.Keyboard;
  const auto& down = keyboard.keyList();
  bool shift = keyboard.keysState().shift, fn = keyboard.keysState().fn;

  std::vector<Held> now;
  std::vector<fh::KeyEvent> pressed;
  for (const auto& p : down) {
    now.push_back({p.x, p.y});
    bool before = std::any_of(held.begin(), held.end(), [&](const Held& h) { return h.x == p.x && h.y == p.y; });
    if (before) continue;
    KeyValue_t value = keyboard.getKeyValue(p);
    uint8_t code = value.value_first;
    fh::KeyEvent e;
    if (code == KEY_ENTER) e.key = fh::Key::Ok;
    else if (code == KEY_BACKSPACE) e.key = fh::Key::Del;
    else if (code == KEY_TAB) e.key = fh::Key::Tab;
    else if (code == KEY_FN || code == KEY_OPT || code == KEY_LEFT_CTRL || code == KEY_LEFT_SHIFT ||
             code == KEY_LEFT_ALT)
      continue;
    // With fn held, the arrow legends on ; . , / work even while typing.
    else if (fn && code == ';') e.key = fh::Key::Up;
    else if (fn && code == '.') e.key = fh::Key::Down;
    else if (fn && code == ',') e.key = fh::Key::Left;
    else if (fn && code == '/') e.key = fh::Key::Right;
    else {
      e.key = fh::Key::Char;
      e.ch = char(shift ? value.value_second : code);
    }
    pressed.push_back(e);
  }
  bool released = now.size() < held.size() + pressed.size();
  held = now;
  if (released || held.empty()) repeatAt = 0;

  for (const auto& e : pressed) {
    send(e);
    // Held arrows repeat, for long lists and panning the map.
    bool arrow = e.key == fh::Key::Up || e.key == fh::Key::Down || e.key == fh::Key::Left || e.key == fh::Key::Right ||
                 (e.key == fh::Key::Char && (e.ch == ';' || e.ch == '.' || e.ch == ',' || e.ch == '/'));
    bool erase = e.key == fh::Key::Del;
    repeating = e;
    repeatAt = arrow || erase ? millis() + 450 : 0;
  }
  if (repeatAt && int32_t(millis() - repeatAt) >= 0) {
    repeatAt = millis() + 90;
    send(repeating);
  }
}

// ---- Serial commands (tools/device.py) ----

uint32_t bootHeap[3];

void printStatus() {
  Serial.printf("FH card=%d flags=%d packs=%d clock=%d heap=%u min=%u largest=%u board=%d screen=%dx%d rot=%d reset=%d\n",
                cardMounted, app->sd.flagCount(), app->sd.packCount(), platform.clockSet(), unsigned(ESP.getFreeHeap()),
                unsigned(ESP.getMinFreeHeap()), unsigned(ESP.getMaxAllocHeap()), int(M5.getBoard()),
                int(M5Cardputer.Display.width()), int(M5Cardputer.Display.height()), int(M5Cardputer.Display.getRotation()),
                int(esp_reset_reason()));
}

bool safePath(const String& path) { return path.length() && path.indexOf("..") < 0 && path[0] != '/'; }

void writeAll(const uint8_t* data, size_t length) {
  uint32_t last = millis();
  while (length && millis() - last < 2000) {
    size_t sent = Serial.write(data, std::min<size_t>(length, 512));
    if (sent) last = millis();
    data += sent;
    length -= sent;
  }
}

/** "crc <path>": the file's length and checksum, so a copy cut short can be carried on. */
void checkFile(const String& path) {
  File file = cardMounted ? SD.open("/fh/" + path, FILE_READ) : File();
  if (!file) {
    Serial.println("CRC -1 0");
    return;
  }
  static uint8_t buffer[4096];
  uint32_t crc = 0, length = 0;
  while (true) {
    const int n = file.read(buffer, sizeof(buffer));
    if (n <= 0) break;
    crc = esp_rom_crc32_le(crc, buffer, n);
    length += n;
  }
  file.close();
  Serial.printf("CRC %u %08x\n", unsigned(length), unsigned(crc));
}

/** "put <path> <size>": the file follows in 4096-byte pieces, each answered with a dot.
 *  "add" is the same but puts them after what the file already has. */
void receiveFile(const String& path, uint32_t size, bool append) {
  if (!cardMounted) {
    Serial.println("ERR no card");
    return;
  }
  platform.closeFiles();
  SD.mkdir("/fh");
  String full = "/fh/" + path;
  for (int at = full.indexOf('/', 4); at > 0; at = full.indexOf('/', at + 1)) SD.mkdir(full.substring(0, at));
  File file = SD.open(full, append ? FILE_APPEND : FILE_WRITE);
  if (!file) {
    Serial.println("ERR cannot write");
    return;
  }
  static uint8_t buffer[4096];
  uint32_t crc = 0, done = 0;
  Serial.println("GO");
  while (done < size) {
    size_t want = std::min<uint32_t>(sizeof(buffer), size - done), have = 0;
    uint32_t last = millis();
    while (have < want) {
      int n = Serial.read(buffer + have, want - have);
      if (n > 0) {
        have += n;
        last = millis();
      } else if (millis() - last > 5000) {
        file.close();
        Serial.println("ERR timed out");
        return;
      } else {
        delay(1);
      }
    }
    if (file.write(buffer, want) != want) {
      file.close();
      Serial.println("ERR card full or failed");
      return;
    }
    crc = esp_rom_crc32_le(crc, buffer, want);
    done += want;
    Serial.print('.');
  }
  file.close();
  Serial.printf("\nOK %08x\n", unsigned(crc));
}

/** Opens the page of every flag in every pack, in a scattered order, and times each. */
void benchmark(int limit, int from) {
  struct Place {
    uint16_t pack, region;
  };
  std::vector<Place> places;
  for (int p = 0; p < app->sd.packCount(); p++) {
    fh::Region region;
    for (int r = 0; app->sd.region(p, r, region); r++)
      if (region.flag >= 0) places.push_back({uint16_t(p), uint16_t(r)});
  }
  if (places.empty()) {
    Serial.println("ERR no flags");
    return;
  }
  // A stride with no common factor visits every place once, jumping around the card.
  size_t count = places.size(), stride = 2053;
  while (std::__gcd(stride, count) != 1) stride++;
  size_t runs = limit > 0 ? std::min<size_t>(limit, count) : count;
  uint32_t worst = 0, slow = 0;
  uint64_t total = 0;
  Place worstPlace = places[0];
  for (size_t i = 0; i < runs; i++) {
    Place place = places[((i + from) * stride) % count];
    uint32_t start = micros();
    fh::openFlag(*app, place.pack, place.region);
    app->show();
    uint32_t took = micros() - start;
    total += took;
    if (took > 200000) slow++;
    if (took > worst) worst = took, worstPlace = place;
    app->pop();
    app->show();
    if (i % 10 == 9)
      Serial.printf("... %u/%u free=%u largest=%u worst_ms=%u\n", unsigned(i + 1), unsigned(runs), unsigned(ESP.getFreeHeap()),
                    unsigned(ESP.getMaxAllocHeap()), unsigned(worst / 1000));
  }
  Serial.printf("BENCH places=%u of %u avg_ms=%.1f max_ms=%.1f over200=%u worst=%u/%u min_heap=%u\n", unsigned(runs),
                unsigned(count), total / 1000.0 / runs, worst / 1000.0, unsigned(slow), worstPlace.pack, worstPlace.region,
                unsigned(ESP.getMinFreeHeap()));
}

void command(String line) {
  line.trim();
  int space = line.indexOf(' ');
  String name = space < 0 ? line : line.substring(0, space);
  String rest = space < 0 ? String() : line.substring(space + 1);
  if (name == "ping") {
    printStatus();
  } else if (name == "key") {
    fh::KeyEvent e;
    if (rest == "ok") e.key = fh::Key::Ok;
    else if (rest == "del") e.key = fh::Key::Del;
    else if (rest == "tab") e.key = fh::Key::Tab;
    else if (rest == "back") e = {fh::Key::Char, '`'};
    else if (rest == "space") e = {fh::Key::Char, ' '};
    else if (rest.length() == 1) e = {fh::Key::Char, rest[0]};
    else {
      Serial.println("ERR unknown key");
      return;
    }
    send(e);
    app->loop();
    Serial.println("OK");
  } else if (name == "shot") {
    Serial.println("SHOT");
    // Redrawn a strip at a time: the whole picture is never in memory at once.
    app->capture([](const uint16_t* rows, int, int count) {
      writeAll(reinterpret_cast<const uint8_t*>(rows), fh::kWidth * count * 2);
    });
    Serial.println("\nOK");
  } else if (name == "time") {
    platform.setEpoch(time_t(rest.toInt()));
    app->showTab(0);
    app->show();
    Serial.println("OK");
  } else if (name == "bench") {
    int space = rest.indexOf(' ');  // "bench <how many> <start at>"
    benchmark(rest.toInt(), space > 0 ? rest.substring(space + 1).toInt() : 0);
  } else if (name == "size") {
    File file = cardMounted && safePath(rest) ? SD.open("/fh/" + rest, FILE_READ) : File();
    Serial.printf("SIZE %ld\n", file ? long(file.size()) : -1L);
  } else if (name == "put" || name == "add") {
    int cut = rest.lastIndexOf(' ');
    String path = rest.substring(0, cut);
    if (cut < 0 || !safePath(path)) Serial.println("ERR usage: put <path> <size>");
    else receiveFile(path, strtoul(rest.substring(cut + 1).c_str(), nullptr, 10), name == "add");
  } else if (name == "crc" && safePath(rest)) {
    checkFile(rest);
  } else if (name == "restart") {
    Serial.println("OK");
    delay(100);
    ESP.restart();
  } else if (name.length()) {
    Serial.println("ERR unknown command");
  }
}

void readSerial() {
  static String line;
  while (Serial.available()) {
    char c = char(Serial.read());
    if (c == '\n') {
      command(line);
      line = "";
    } else if (line.length() < 200) {
      line += c;
    }
  }
}

}  // namespace

void setup() {
  Serial.setRxBufferSize(8192);
  Serial.begin(115200);
  auto config = M5.config();
  M5Cardputer.begin(config, true);
  // Landscape, keyboard at the bottom. M5GFX 0.3 builds the quarter turn into the panel
  // (older versions wanted 1 here), so platformio.ini pins the version.
  M5Cardputer.Display.setRotation(0);
  M5Cardputer.Display.fillScreen(TFT_BLACK);
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Speaker.setVolume(110);
  LittleFS.begin(true);
  platform.startSession();
  // The big screen and the card share a bus: keep the card deselected, set the screen up
  // first (it restarts Arduino's SPI), then mount.
  pinMode(kSdCs, OUTPUT);
  digitalWrite(kSdCs, HIGH);
  bigscreen::begin();
  SPI.begin(kSdSck, kSdMiso, kSdMosi, kSdCs);
  // A reset in the middle of a read leaves the card (still powered) deaf to the first try.
  for (int tries = 0; tries < 4 && !cardMounted; tries++) {
    if (tries) SD.end(), delay(150);
    cardMounted = SD.begin(kSdCs, SPI, 25000000, "/sd", 5);  // the four kept open, and one more
  }

  uint32_t afterCard = ESP.getFreeHeap();
  app = new fh::App(platform);
  uint32_t afterApp = ESP.getFreeHeap();
  app->canvas.fallback = fallbackGlyph;
  app->begin();
  bootHeap[0] = afterCard, bootHeap[1] = afterApp, bootHeap[2] = ESP.getFreeHeap();

  // Set the clock from the saved network, without holding up the app.
  std::string network = platform.wifiNetwork();
  if (!network.empty() && !platform.clockSet()) platform.startSync(network, platform.savedPassword(network));
}

void loop() {
  readKeyboard();
  if (M5.BtnA.wasPressed()) {
    platform.toggleMirror();
    app->applySettings();
  }
  readSerial();
  if (platform.stepSync() > 0 && !touched) app->showTab(0);
  app->loop();
  delay(8);
}

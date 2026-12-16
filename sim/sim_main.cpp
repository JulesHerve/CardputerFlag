// Runs the app on the computer: the same screens, the real card folder, keys from a script.
//   python sim/run.py <script.txt> <out-dir>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "app.h"

using namespace fh;

struct SimPlatform : Platform {
  std::string card, out;
  std::map<std::string, std::string> files;
  int64_t clock = 0;  // UTC ms
  uint32_t elapsed = 0;
  bool set = false;
  std::vector<uint16_t> screen = std::vector<uint16_t>(kWidth * kHeight);
  std::vector<uint16_t> small = std::vector<uint16_t>(240 * 135);
  bool smallOn = true;
  long reads = 0;
  long long bytes = 0;

  bool sdRead(const std::string& path, uint32_t offset, void* into, uint32_t length) override {
    // What the app saved is in the out folder.
    const bool saved = path.rfind("share/", 0) == 0;
    std::ifstream f(saved ? out + "/" + path.substr(6) : card + "/" + path, std::ios::binary);
    if (!f) return false;
    f.seekg(offset);
    f.read(static_cast<char*>(into), length);
    reads++;
    bytes += length;
    return bool(f);
  }
  bool sdWrite(const std::string& path, const std::string& data, bool append) override {
    std::string name = path.substr(path.find_last_of('/') + 1);
    std::ofstream f(out + "/" + name, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    f.write(data.data(), std::streamsize(data.size()));
    return bool(f);
  }
  std::string load(const std::string& name) override { return files.count(name) ? files[name] : std::string(); }
  bool save(const std::string& name, const std::string& data) override {
    files[name] = data;
    return true;
  }
  void remove(const std::string& name) override { files.erase(name); }
  // With no clock set, a day is added at each start, as on the device.
  int64_t now() override { return set ? clock + elapsed : (1735689600LL + 86400) * 1000 + elapsed; }
  uint32_t ticks() override { return elapsed; }
  bool clockSet() override { return set; }
  // The simulator's time zone is UTC.
  LocalTime localTime(int64_t ms) override {
    int64_t minutes = ms / 60000;
    LocalTime t;
    civilFromDays(int(minutes / 1440), t.year, t.month, t.day);
    t.hour = int(minutes % 1440) / 60;
    t.minute = int(minutes % 60);
    return t;
  }
  void setClock(const LocalTime& t) override {
    clock = (int64_t(daysFromCivil(t.year, t.month, t.day)) * 1440 + t.hour * 60 + t.minute) * 60000 - elapsed;
    set = true;
  }
  void setTimeZone(const std::string&) override {}
  void present(const uint16_t* rows, int top, int count) override {
    std::copy(rows, rows + count * kWidth, screen.begin() + top * kWidth);
  }
  void presentSmall(const uint16_t* rows, int top, int count) override {
    for (int y = 0; y < count; y++) std::copy(rows + y * kWidth, rows + y * kWidth + 240, small.begin() + (top + y) * 240);
  }
  void smallPower(bool on) override { smallOn = on; }
  void beep(Beep) override {}
  void brightness(int) override {}
  int battery() override { return 87; }
  std::vector<std::string> wifiScan() override { return {"Home network", "Phone hotspot"}; }
  bool wifiSync(const std::string&, const std::string&) override { return false; }
  std::string wifiNetwork() override { return ""; }

  void shot(const std::string& name, bool little = false) {
    std::ofstream f(out + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << (little ? 240 : kWidth) << " " << (little ? 135 : kHeight) << "\n255\n";
    for (uint16_t c : little ? small : screen) {
      char rgb[3] = {char((c >> 11) * 255 / 31), char(((c >> 5) & 63) * 255 / 63), char((c & 31) * 255 / 31)};
      f.write(rgb, 3);
    }
  }
};

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: sim <card dir> <script> <out dir>\n");
    return 2;
  }
  SimPlatform platform;
  platform.card = argv[1];
  platform.out = argv[3];
  App app(platform);
  // Characters outside the built-in fonts (the device uses its own CJK font): a box here.
  app.canvas.fallback = [&](uint32_t, int x, int baseline, uint16_t color, int cap, bool draw) {
    if (draw)
      for (int i = 0; i < cap; i++) {
        app.canvas.pixel(x, baseline - i - 1, color);
        app.canvas.pixel(x + cap - 2, baseline - i - 1, color);
        app.canvas.pixel(x + i % (cap - 1), baseline - 1, color);
        app.canvas.pixel(x + i % (cap - 1), baseline - cap, color);
      }
    return cap;
  };
  app.begin();

  std::ifstream script(argv[2]);
  std::string line;
  auto step = [&](uint32_t ms) {
    platform.elapsed += ms;
    app.loop();
  };
  auto send = [&](Key key, char ch) {
    app.input({key, ch});
    step(30);
  };
  int number = 0;
  while (std::getline(script, line)) {
    number++;
    std::istringstream in(line);
    std::string command, rest;
    in >> command;
    std::getline(in, rest);
    if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
    if (command.empty() || command[0] == '#') continue;
    if (command == "clock") {
      LocalTime t;
      std::sscanf(rest.c_str(), "%d-%d-%d %d:%d", &t.year, &t.month, &t.day, &t.hour, &t.minute);
      platform.setClock(t);
      // Screens read the date when opened.
      app.showTab(0);
      app.show();
    } else if (command == "key") {
      for (char c : rest) send(Key::Char, c);
    } else if (command == "type") {
      for (char c : rest) send(Key::Char, c);
    } else if (command == "ok") {
      send(Key::Ok, 0);
    } else if (command == "back") {
      send(Key::Char, '`');
    } else if (command == "tab") {
      send(Key::Tab, 0);
    } else if (command == "del") {
      send(Key::Del, 0);
    } else if (command == "wait") {
      uint32_t total = uint32_t(std::atoi(rest.c_str()));
      for (uint32_t at = 0; at < total; at += 100) step(100);
    } else if (command == "shot") {
      step(30);
      platform.shot(rest);
    } else if (command == "small") {
      step(600);
      platform.shot(rest, true);
    } else if (command == "dump") {
      std::printf("--- %s ---\n%s\n", rest.c_str(), platform.load(rest).c_str());
    } else {
      std::fprintf(stderr, "line %d: unknown command %s\n", number, command.c_str());
      return 2;
    }
  }
  std::printf("card: %ld reads, %lld bytes\n", platform.reads, platform.bytes);
  return 0;
}

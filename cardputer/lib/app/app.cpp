#include "app.h"
#include "screens.h"  // openSettings

#include <new>

#include <algorithm>

#include "ui.h"

namespace fh {

namespace {

App* releaseHolder = nullptr;

// Out of memory: the decoded pictures go first, as they can always be read again.
void releaseMemory() {
  if (releaseHolder && releaseHolder->dropPictures()) return;
  std::set_new_handler(nullptr);  // nothing left to give up: let the allocation fail
}

}  // namespace

const uint16_t kOr = rgb(0xFFD21E), kOrDeep = rgb(0xF2BF00), kSable = rgb(0x141312), kPaper = rgb(0xF6F5F4),
               kWhite = rgb(0xFFFFFF), kGrey300 = rgb(0xD6D2CC), kGrey500 = rgb(0xA39E98), kGrey700 = rgb(0x615D59);

Palette paletteFor(bool dark) {
  if (!dark) {
    return {kPaper, kWhite, kSable, kGrey700, kGrey500, rgb(0xE6E4E1), rgb(0xEFEDEA), kOr, kSable, rgb(0xB42318), kPaper,
            kSable, kWhite, rgb(0xFFF4C2)};
  }
  return {kSable, rgb(0x1F1E1C), kPaper, kGrey500, kGrey700, rgb(0x2E2C2A), rgb(0x2A2826), kOr, kSable, rgb(0xFF6B5E),
          rgb(0x2A2826), kPaper, kSable, rgb(0x3A3320)};
}

App::App(Platform& p)
    : platform(p),
      sd([&p](const std::string& name, uint32_t offset, void* into, uint32_t length) {
        return p.sdRead(name, offset, into, length);
      }),
      store(p, sd),
      colors(paletteFor(false)) {}

void App::applySettings() {
  colors = paletteFor(store.settings.dark);
  platform.brightness(store.settings.brightness);
  platform.setTimeZone(store.settings.timeZone);
  redraw();
}

void App::begin() {
  releaseHolder = this;
  std::set_new_handler(releaseMemory);
  store.load();
  applySettings();
  lastKey_ = platform.ticks();
  if (!sd.open()) {
    stack_.push_back(makeMessage(*this, "No flag data",
                                 sd.error() + ". Copy the \"fh\" folder to the SD card, then restart."));
  } else {
    stack_.push_back(makeTab(*this, 0));
  }
  render();
}

int App::today() {
  LocalTime t = localNow();
  return dayNumber(t.year, t.month, t.day);
}

void App::push(std::unique_ptr<Screen> screen) { changes_.push_back({Change::Push, std::move(screen), 0}); }
void App::replace(std::unique_ptr<Screen> screen) { changes_.push_back({Change::Replace, std::move(screen), 0}); }
void App::pop() { changes_.push_back({Change::Pop, nullptr, 0}); }
void App::showTab(int tab) { changes_.push_back({Change::Tab, nullptr, tab}); }

void App::apply() {
  while (!changes_.empty()) {
    Change change = std::move(changes_.front());
    changes_.erase(changes_.begin());
    switch (change.kind) {
      case Change::Push:
        if (!stack_.empty()) stack_.back()->cover();
        stack_.push_back(std::move(change.screen));
        break;
      case Change::Replace:
        if (!stack_.empty()) stack_.pop_back();
        stack_.push_back(std::move(change.screen));
        break;
      case Change::Pop:
        if (stack_.size() > 1) {
          stack_.pop_back();
          stack_.back()->resume();
        }
        break;
      case Change::Tab:
        stack_.clear();
        stack_.push_back(makeTab(*this, change.tab));
        break;
    }
    dirty_ = true;
  }
}

void App::input(KeyEvent event) {
  lastKey_ = platform.ticks();
  if (asleep_) {
    // Any key wakes the idle screen, and does nothing else.
    asleep_ = false;
    platform.brightness(store.settings.brightness);
    pop();
    apply();
    render();
    return;
  }
  if (stack_.empty()) return;
  // A key clears a message that has had time to be read.
  if (!toast_.empty() && int32_t(platform.ticks() + 1900 - toastUntil_) >= 0) toast_.clear();
  Screen& screen = *stack_.back();
  TextMode mode = screen.textMode();
  if (event.key == Key::Char) {
    char c = event.ch;
    if (c == '`') event.key = Key::Back;
    else if (mode != TextMode::Raw && c == ';') event.key = Key::Up;
    else if (mode != TextMode::Raw && c == '.') event.key = Key::Down;
    else if (mode == TextMode::None && c == ',') event.key = Key::Left;
    else if (mode == TextMode::None && c == '/' && screen.tab() != 0) event.key = Key::Right;
  }
  if (mode == TextMode::None && event.key == Key::Char && screen.tab() >= 0 && event.ch >= '1' && event.ch <= '2') {
    showTab(event.ch - '1');
  } else if (mode == TextMode::None && event.key == Key::Char && screen.tab() >= 0 && event.ch == '0') {
    openSettings(*this);
  } else {
    screen.key(event);
  }
  apply();
  dirty_ = true;
}

void App::loop() {
  if (stack_.empty()) return;
  uint32_t now = platform.ticks();
  if (!toast_.empty() && int32_t(now - toastUntil_) >= 0) {
    toast_.clear();
    dirty_ = true;
  }
  if (toast_.empty() && !waiting_.empty()) {
    toast_ = waiting_.front();
    waiting_.erase(waiting_.begin());
    toastUntil_ = now + 2500;
    beep(Beep::Earned);
    dirty_ = true;
  }
  LocalTime t = localNow();
  if (t.minute != lastMinute_) {
    lastMinute_ = t.minute;
    dirty_ = true;
  }
  stack_.back()->tick();
  apply();
  uint32_t idle = uint32_t(store.settings.idleMinutes) * 60000u;
  if (!asleep_ && idle && now - lastKey_ > idle && sd.packCount() && stack_.back()->textMode() == TextMode::None) {
    asleep_ = true;
    platform.brightness(std::max(10, store.settings.brightness / 4));
    push(makeIdle(*this));
    apply();
  }
  if (dirty_) render();
}

void App::render() {
  dirty_ = false;
  canvas.unclip();
  Screen& top = *stack_.back();
  Guide guide;
  if (store.settings.keyGuide) guide = top.guide();
  guiding_ = !guide.keys.empty();
  if (guiding_) {
    // The guide is drawn and sent first, in the same picture: there's no memory for a second.
    std::string content = std::string(guide.title) + std::to_string(top.tab()) + (store.settings.dark ? "d" : "l");
    for (const Hint& h : guide.keys) content += std::string("|") + h.key + " " + h.label;
    if (content != shownGuide_) {
      drawKeyGuide(*this, guide, top.tab());
      platform.presentGuide(canvas);
      shownGuide_ = content;
    }
  } else {
    shownGuide_.clear();
  }
  top.draw(canvas);
  canvas.unclip();
  if (!toast_.empty()) {
    std::vector<std::string> lines = canvas.wrap(F7B, toast_, kWidth - 24);
    int h = int(lines.size()) * 13 + 6, y = kHeight - 20 - h;
    int w = 0;
    for (const auto& l : lines) w = std::max(w, canvas.width(F7B, l));
    canvas.round((kWidth - w) / 2 - 8, y, w + 16, h, 6, colors.ink);
    for (size_t i = 0; i < lines.size(); i++)
      canvas.text(F7B, lines[i], kWidth / 2, y + 13 + int(i) * 13, colors.onInk, Align::Center);
  }
  platform.present(canvas, !guiding_);
}

void App::toggleSmallScreen() {
  store.settings.keyGuide = !store.settings.keyGuide;
  store.saveSettings();
  redraw();
}

void App::show() {
  apply();
  render();
}

void App::toast(const std::string& message, uint32_t ms) {
  toast_ = message;
  toastUntil_ = platform.ticks() + ms;
  dirty_ = true;
}

void App::beep(Beep kind) {
  if (store.settings.sound) platform.beep(kind);
}

void App::checkAchievements() {
  if (!platform.clockSet()) return;
  for (const auto& title : store.newAchievements(today())) waiting_.push_back("Achievement: " + title);
}

const FlagInfo& App::flag(int index) {
  for (auto it = infos_.begin(); it != infos_.end(); ++it) {
    if (it->first == index) {
      infos_.splice(infos_.begin(), infos_, it);
      return infos_.front().second;
    }
  }
  infos_.push_front({index, sd.flag(index)});
  // Enough for the busiest screen; a reference stays valid until 30 other flags are asked for.
  if (infos_.size() > 30) infos_.pop_back();
  return infos_.front().second;
}

constexpr size_t kImageCache = 20 * 1024;  // decoded pictures kept for redrawing

const std::vector<uint8_t>& App::pixels(int index, ImageSize size) {
  for (auto it = images_.begin(); it != images_.end(); ++it) {
    if (it->flag == index && it->size == size) {
      images_.splice(images_.begin(), images_, it);
      return images_.front().bytes;
    }
  }
  static const char* const files[] = {"img_l.bin", "img_m.bin", "img_s.bin", "img_t.bin"};
  const FlagInfo& info = flag(index);
  const size_t need = size_t(info.w[size]) * info.h[size] * 2;
  // Room is made before the new picture is allocated: with no PSRAM both don't fit for long.
  size_t total = need;
  for (auto it = images_.begin(); it != images_.end();) {
    total += it->bytes.size();
    if (total > kImageCache) it = images_.erase(it);
    else ++it;
  }
  std::vector<uint8_t> room;
  try {
    room.resize(need);
  } catch (const std::bad_alloc&) {
    images_.clear();  // try once more with nothing else held; failing that, draw no picture
    try {
      room.resize(need);
    } catch (const std::bad_alloc&) {
    }
  }
  Cached entry{index, size, std::move(room)};
  if (entry.bytes.empty() || !sd.read(files[size], info.offset[size], entry.bytes.data(), uint32_t(entry.bytes.size())))
    entry.bytes.clear();
  images_.push_front(std::move(entry));
  return images_.front().bytes;
}

App::Area App::drawFlag(int index, int x, int y, int w, int h, bool mat) {
  if (index < 0 || index >= sd.flagCount()) return {x, y, 0, 0};
  const FlagInfo info = flag(index);
  if (!info.w[kLarge]) return {x, y, 0, 0};
  bool frame = mat && !info.shaped && w >= 20;
  int bw = w - (frame ? 2 : 0), bh = h - (frame ? 2 : 0);
  // The stored size to start from: the smallest that is at least as big as what's drawn.
  int size = kLarge;
  for (int s = kTiny; s > kLarge; s--) {
    if (info.w[s] >= bw || info.h[s] >= bh) {
      size = s;
      break;
    }
  }
  int sw = info.w[size], sh = info.h[size];
  float scale = std::min({float(bw) / sw, float(bh) / sh, 1.0f});
  int dw = std::max(1, int(sw * scale + 0.5f)), dh = std::max(1, int(sh * scale + 0.5f));
  int dx = x + (w - dw) / 2, dy = y + (h - dh) / 2;
  const std::vector<uint8_t>& bytes = pixels(index, ImageSize(size));
  if (bytes.empty()) return {x, y, 0, 0};
  if (frame) canvas.fill(dx - 1, dy - 1, dw + 2, dh + 2, kWhite);
  canvas.image(bytes.data(), sw, sh, dx, dy, dw, dh, info.shaped);
  return {dx, dy, dw, dh};
}

void App::sharePicture(const std::string& name) {
  // A 24-bit BMP of the screen at twice its size, so it opens anywhere. Written a row at a
  // time: the whole picture doesn't fit in memory.
  const int w = kWidth * 2, h = kHeight * 2, row = w * 3;
  std::string header(54, '\0');
  auto put = [&](int at, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; i++) header[at + i] = char((v >> (8 * i)) & 0xFF);
  };
  header[0] = 'B';
  header[1] = 'M';
  put(2, uint32_t(54 + row * h), 4);
  put(10, 54, 4);
  put(14, 40, 4);
  put(18, w, 4);
  put(22, h, 4);
  put(26, 1, 2);
  put(28, 24, 2);
  // Without any toast over it.
  toast_.clear();
  render();
  const std::string path = "share/" + name + ".bmp";
  bool saved = platform.sdWrite(path, header);
  std::string rows;
  rows.reserve(row * 8);
  for (int y = 0; y < h && saved; y++) {
    for (int x = 0; x < w; x++) {
      uint16_t c = canvas.data()[((h - 1 - y) / 2) * kWidth + x / 2];
      rows += char((c & 31) * 255 / 31);
      rows += char(((c >> 5) & 63) * 255 / 63);
      rows += char((c >> 11) * 255 / 31);
    }
    if (rows.size() >= size_t(row) * 8 || y == h - 1) {
      saved = platform.sdWrite(path, rows, true);
      rows.clear();
    }
  }
  toast(saved ? "Saved to /fh/share/" + name + ".bmp" : "Couldn't write to the SD card");
}

}  // namespace fh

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

const uint16_t kOr = rgb(0xFFD21A), kOrDeep = rgb(0xD9AC00), kSable = rgb(0x111111), kPaper = rgb(0xF6F6F6),
               kWhite = rgb(0xFFFFFF), kGrey300 = rgb(0xD5D2C8), kGrey500 = rgb(0x9A9A9A), kGrey700 = rgb(0x4F4F4F);

Palette paletteFor(bool dark) {
  Palette p;
  p.background = dark ? rgb(0x111111) : rgb(0xF6F6F6);
  p.card = dark ? rgb(0x1F211F) : rgb(0xFFFFFF);
  p.text = dark ? rgb(0xF7F7F7) : rgb(0x111111);
  p.text2 = dark ? rgb(0xBDBDBD) : rgb(0x4F4F4F);
  p.text3 = dark ? rgb(0x8A8A8A) : rgb(0x6F6F6F);  // placeholders and answers not picked
  p.separator = dark ? rgb(0x333333) : rgb(0xDCDCDC);
  p.keyBorder = rgb(0x8A8A8A);
  p.keyBar = dark ? rgb(0x1A1A1A) : rgb(0xFFFFFF);
  p.tint = rgb(0xFFD21A);
  p.onTint = rgb(0x111111);
  p.danger = dark ? rgb(0xFF6B60) : rgb(0xB3150F);
  p.specimen = dark ? rgb(0x2A2A2A) : rgb(0xEDEDED);
  p.ink = dark ? rgb(0xF7F7F7) : rgb(0x111111);
  p.onInk = dark ? rgb(0x111111) : rgb(0xFFFFFF);
  return p;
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
                                 sd.error() + ". Copy the \xE2\x80\x9C" "fh\xE2\x80\x9D folder to the SD card, then restart."));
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

void App::layOut() {
  Screen& top = *stack_.back();
  hints_ = store.settings.keyHints ? top.hints() : std::vector<Hint>();
  bottom_ = keyBarTop(*this, hints_);
}

void App::drawStrip(int top, bool messages) {
  canvas.setBand(top);
  stack_.back()->draw(canvas);
  canvas.unclip();
  drawKeyBar(*this, hints_);
  if (messages && !toast_.empty()) {
    std::vector<std::string> lines = canvas.wrap(F15B, toast_, kWidth - 40);
    int h = int(lines.size()) * 19 + 10, y = bottom_ - 6 - h;
    int w = 0;
    for (const auto& l : lines) w = std::max(w, canvas.width(F15B, l));
    canvas.round((kWidth - w) / 2 - 12, y, w + 24, h, 9, colors.ink);
    for (size_t i = 0; i < lines.size(); i++)
      canvas.text(F15B, lines[i], kWidth / 2, y + 19 + int(i) * 19, colors.onInk, Align::Center);
  }
}

void App::render() {
  dirty_ = false;
  layOut();
  for (int top = 0; top < kHeight; top += kBand) {
    drawStrip(top, true);
    platform.present(canvas.data(), top, canvas.bandRows());
  }
}

void App::capture(const std::function<void(const uint16_t*, int, int)>& sink, bool fromBottom) {
  layOut();
  for (int i = 0; i * kBand < kHeight; i++) {
    int top = (fromBottom ? (kHeight - 1) / kBand - i : i) * kBand;
    drawStrip(top, false);
    sink(canvas.data(), top, canvas.bandRows());
  }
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

constexpr size_t kImageCache = 32 * 1024;  // decoded pictures kept for redrawing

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

App::Area App::drawFlag(int index, int x, int y, int w, int h, int border, uint16_t borderColor) {
  if (index < 0 || index >= sd.flagCount()) return {x, y, 0, 0};
  const FlagInfo info = flag(index);
  if (!info.w[kLarge]) return {x, y, 0, 0};
  if (info.shaped) border = 0;
  int bw = w - 2 * border, bh = h - 2 * border;
  // The stored size to start from: the smallest that is at least as big as what's drawn.
  int size = kLarge;
  for (int s = kTiny; s > kLarge; s--) {
    if (info.w[s] >= bw || info.h[s] >= bh) {
      size = s;
      break;
    }
  }
  int sw = info.w[size], sh = info.h[size];
  float scale = std::min(float(bw) / sw, float(bh) / sh);
  int dw = std::max(1, int(sw * scale + 0.5f)), dh = std::max(1, int(sh * scale + 0.5f));
  int dx = x + (w - dw) / 2, dy = y + (h - dh) / 2;
  // Outside this strip: nothing to read from the card.
  if (!canvas.visible(dy - border, dh + 2 * border)) return {dx, dy, dw, dh};
  const std::vector<uint8_t>& bytes = pixels(index, ImageSize(size));
  if (bytes.empty()) return {x, y, 0, 0};
  if (border) canvas.fill(dx - border, dy - border, dw + 2 * border, dh + 2 * border, borderColor);
  canvas.image(bytes.data(), sw, sh, dx, dy, dw, dh, info.shaped);
  return {dx, dy, dw, dh};
}

void App::sharePicture(const std::string& name) {
  // A 24-bit BMP of the screen. A BMP runs from the bottom row up, so the strips are drawn
  // lowest first and each is written as it comes: the whole picture doesn't fit in memory.
  const int row = kWidth * 3;
  std::string header(54, '\0');
  auto put = [&](int at, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; i++) header[at + i] = char((v >> (8 * i)) & 0xFF);
  };
  header[0] = 'B';
  header[1] = 'M';
  put(2, uint32_t(54 + row * kHeight), 4);
  put(10, 54, 4);
  put(14, 40, 4);
  put(18, kWidth, 4);
  put(22, kHeight, 4);
  put(26, 1, 2);
  put(28, 24, 2);
  const std::string path = "share/" + name + ".bmp";
  bool saved = platform.sdWrite(path, header);
  toast_.clear();
  capture(
      [&](const uint16_t* pixels, int, int count) {
        std::string rows;
        rows.reserve(row * 8);
        for (int y = count - 1; y >= 0 && saved; y--) {
          for (int x = 0; x < kWidth; x++) {
            uint16_t c = pixels[y * kWidth + x];
            rows += char((c & 31) * 255 / 31);
            rows += char(((c >> 5) & 63) * 255 / 63);
            rows += char((c >> 11) * 255 / 31);
          }
          if (rows.size() >= size_t(row) * 8 || y == 0) {
            saved = platform.sdWrite(path, rows, true);
            rows.clear();
          }
        }
      },
      true);
  toast(saved ? "Saved to /fh/share/" + name + ".bmp" : "Couldn't write to the SD card");
}

}  // namespace fh

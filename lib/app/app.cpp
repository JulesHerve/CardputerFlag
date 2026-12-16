#include "app.h"
#include "screens.h"  // openSettings

#include <cstring>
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

const uint16_t kOr = rgb(0xFFD200), kOrDeep = rgb(0xD9AC00), kSable = rgb(0x000000), kPaper = rgb(0xFFFFFF),
               kWhite = rgb(0xFFFFFF), kGrey300 = rgb(0xC4C4C4), kGrey500 = rgb(0x7A7A7A), kGrey700 = rgb(0x3A3A3A);

const Accent kAccents[kAccentCount] = {{"Classic", 0},        {"Red", 0xD00018},    {"Orange", 0xFF8A00},
                                       {"Green", 0x007A33},   {"Blue", 0x0057D8},   {"Purple", 0x7A28C8},
                                       {"Pink", 0xD8006C}};

Palette paletteFor(bool dark, int accent) {
  // Kept far apart on purpose: pure black and white, and a selection that can't be missed.
  Palette p;
  p.background = dark ? rgb(0x000000) : rgb(0xFFFFFF);
  p.card = dark ? rgb(0x303030) : rgb(0xE0E0E0);
  p.text = dark ? rgb(0xFFFFFF) : rgb(0x000000);
  p.text2 = dark ? rgb(0xE6E6E6) : rgb(0x1C1C1C);
  p.text3 = dark ? rgb(0xA8A8A8) : rgb(0x4A4A4A);  // placeholders and answers not picked
  p.separator = dark ? rgb(0x8A8A8A) : rgb(0x5A5A5A);
  p.keyBorder = dark ? rgb(0xFFFFFF) : rgb(0x000000);
  p.keyBar = dark ? rgb(0x000000) : rgb(0xFFFFFF);
  p.tint = dark ? rgb(0xFFE000) : rgb(0x000000);
  p.onTint = dark ? rgb(0x000000) : rgb(0xFFE000);
  p.danger = dark ? rgb(0xFF5040) : rgb(0xC80000);
  p.specimen = dark ? rgb(0x303030) : rgb(0xD0D0D0);
  p.ink = dark ? rgb(0xFFFFFF) : rgb(0x000000);
  p.onInk = dark ? rgb(0x000000) : rgb(0xFFFFFF);
  p.flagEdge = dark ? rgb(0x9A9A9A) : rgb(0x1C1C1C);
  if (accent > 0 && accent < kAccentCount) {
    p.tint = rgb(kAccents[accent].color);
    // Orange is light enough to need black on it; the others take white.
    p.onTint = accent == 2 ? rgb(0x000000) : rgb(0xFFFFFF);
  }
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
  colors = paletteFor(store.settings.dark, store.settings.accent);
  canvas.largeText = store.settings.largeText;
  platform.brightness(store.settings.brightness);
  platform.setTimeZone(store.settings.timeZone);
  platform.smallPower(store.settings.smallScreen);
  smallShown_.clear();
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
    platform.smallPower(store.settings.smallScreen);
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
    platform.smallPower(false);
    push(makeIdle(*this));
    apply();
  }
  if (dirty_) render();
  else if (now - smallCheckedAt_ >= 500) renderSmall();
}

void App::layOut() {
  Screen& top = *stack_.back();
  hints_ = store.settings.keyHints ? top.hints() : std::vector<Hint>();
  smallKeys_ = top.smallKeys();
  bottom_ = keyBarTop(*this, hints_, smallKeys_);
}

void App::drawStrip(int top, bool messages) {
  canvas.setBand(top);
  stack_.back()->draw(canvas);
  canvas.unclip();
  drawKeyBar(*this, hints_, smallKeys_);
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
  renderSmall();
}

void App::renderSmall() {
  const uint32_t now = platform.ticks();
  smallCheckedAt_ = now;
  if (asleep_ || !store.settings.smallScreen || stack_.empty()) return;
  // The battery reading wanders: it is read now and then, not at every redraw.
  if (battery_ < 0 || now - batteryAt_ >= 30000) battery_ = platform.battery(), batteryAt_ = now;
  const Status status = stack_.back()->status();
  const std::vector<Hint> hints = stack_.back()->hints();
  std::string shown = status.title + '\n' + status.big + '\n' + status.line + '\n' +
                      std::to_string(int(status.timeLeft * 240)) + ' ' + std::to_string(battery_) +
                      (store.settings.dark ? "d" : "l") + std::to_string(store.settings.accent);
  for (const auto& h : hints) shown += std::string(h.key) + h.label;
  if (shown == smallShown_) return;
  smallShown_ = shown;
  const bool large = canvas.largeText;
  canvas.largeText = false;
  for (int top = 0; top < kSmallHeight; top += kBand) {
    canvas.setBand(top);
    drawSmallScreen(*this, status, hints, battery_);
    platform.presentSmall(canvas.data(), top, std::min(kBand, kSmallHeight - top));
  }
  canvas.largeText = large;
  canvas.unclip();
}

bool App::drawBigFlag(int index) {
  uint8_t header[12], record[12];
  if (index < 0 || !sd.read("big.bin", 0, header, sizeof(header)) || std::memcmp(header, "FHBG", 4)) return false;
  auto word = [](const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
  };
  if (uint32_t(index) >= word(header + 8) || !sd.read("big.bin", 12 + uint32_t(index) * 12, record, sizeof(record)))
    return false;
  uint32_t at = word(record);
  const uint32_t end = at + word(record + 4);
  const int w = record[8] | record[9] << 8, h = record[10] | record[11] << 8;
  if (w <= 0 || h <= 0 || w > kWidth || h > kHeight) return false;
  const int left = (kWidth - w) / 2, top = (kHeight - h) / 2;
  // The runs from the first pixel on, as far down as this strip reaches. Many of the source
  // pictures end in a half-blended row, which shows as a thin line, so the row above it is
  // drawn twice instead.
  const int stop = std::min(h - 1, canvas.clipBottom() - top) * w;
  uint8_t block[512];
  uint32_t blockAt = 0, blockEnd = 0;
  auto next = [&](uint8_t& out) {
    if (at >= blockEnd) {
      if (at >= end) return false;
      blockAt = at;
      blockEnd = std::min<uint32_t>(end, at + sizeof(block));
      if (!sd.read("big.bin", blockAt, block, blockEnd - blockAt)) return false;
    }
    out = block[at++ - blockAt];
    return true;
  };
  auto paint = [&](int from, int count, uint16_t color) {
    if (color == kTransparent) return;
    while (count > 0) {
      const int x = from % w, n = std::min(count, w - x);
      canvas.fill(left + x, top + from / w, n, from / w == h - 2 ? 2 : 1, color);
      from += n, count -= n;
    }
  };
  for (int p = 0; p < stop;) {
    uint8_t token, high, low;
    if (!next(token)) break;
    const bool run = token < 128;
    const int count = run ? token + 1 : token - 127;
    for (int i = 0; i < (run ? 1 : count); i++) {
      if (!next(high) || !next(low)) return true;
      paint(p + i, run ? count : 1, uint16_t(high << 8 | low));
    }
    p += count;
  }
  return true;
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
  // A flag that isn't a rectangle has no frame: it gets a white ring round its own shape.
  const bool framed = !info.shaped && border > 0;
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
  // The ring is as wide as the picture's size allows; a hairline round it shows it on white.
  const int longest = std::max(dw, dh), ring = !info.shaped ? 0 : longest >= 72 ? 4 : longest >= 40 ? 2 : 1;
  const int reach = info.shaped ? ring + 1 : framed ? border : 1;
  // Outside this strip: nothing to read from the card.
  if (!canvas.visible(dy - reach, dh + 2 * reach)) return {dx, dy, dw, dh};
  const std::vector<uint8_t>& bytes = pixels(index, ImageSize(size));
  if (bytes.empty()) return {x, y, 0, 0};
  if (info.shaped) {
    canvas.outline(bytes.data(), sw, sh, dx, dy, dw, dh, ring + 1, kSable);
    canvas.outline(bytes.data(), sw, sh, dx, dy, dw, dh, ring, kWhite);
  } else {
    // With no frame asked for, a thin edge keeps a pale flag apart from the page.
    canvas.fill(dx - reach, dy - reach, dw + 2 * reach, dh + 2 * reach, framed ? borderColor : colors.flagEdge);
  }
  canvas.image(bytes.data(), sw, sh, dx, dy, dw, dh, info.shaped);
  return {dx, dy, dw, dh};
}

/** A flag's name as a file name: the characters a card can't hold become dashes. */
static std::string fileName(const std::string& title) {
  std::string name;
  for (char c : title) name += (uint8_t(c) < 32 || std::string("\\/:*?\"<>|").find(c) != std::string::npos) ? '-' : c;
  while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
  return name.empty() ? "Flag" : name;
}

void App::savePicture(const std::string& title, int flag) {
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
  // The header's spare bytes say which flag this is. Two places can share a name: the second
  // is saved as "Name (2)" and doesn't write over the first.
  const uint32_t mark = uint32_t(flag + 2);
  put(6, mark, 4);
  std::string name = fileName(title);
  for (int copy = 2; copy <= 20; copy++) {
    uint8_t taken[4];
    if (!platform.sdRead("share/" + name + ".bmp", 6, taken, 4)) break;
    if ((taken[0] | taken[1] << 8 | taken[2] << 16 | uint32_t(taken[3]) << 24) == mark) break;
    name = fileName(title) + " (" + std::to_string(copy) + ")";
  }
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

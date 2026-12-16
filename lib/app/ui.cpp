#include "ui.h"

#include <algorithm>
#include <cstdio>

namespace fh {

namespace {

/** The bar's sizes: the usual one, and a shallower one for screens short of room. */
struct Bar {
  const Font& font;
  int keyHigh, lineHigh, pad, keyWidth, keyPad;
};
const Bar& barFor(bool small) {
  static const Bar usual{F14B, 21, 24, 5, 23, 8}, slim{F13, 16, 18, 3, 18, 6};
  return small ? slim : usual;
}

int capWidth(App& app, const Bar& bar, const Hint& h) {
  return std::max(bar.keyWidth, app.canvas.width(bar.font, h.key) + bar.keyPad);
}
int hintWidth(App& app, const Bar& bar, const Hint& h) {
  return capWidth(app, bar, h) + 3 + app.canvas.width(bar.font, h.label);
}

/** The keys split into lines that fit the screen's width. */
std::vector<std::vector<const Hint*>> barLines(App& app, const Bar& bar, const std::vector<Hint>& hints) {
  std::vector<std::vector<const Hint*>> lines;
  int used = 0;
  for (const auto& h : hints) {
    int w = hintWidth(app, bar, h);
    if (lines.empty() || used + 2 + w > kWidth - 1) {
      lines.push_back({});
      used = 0;
    }
    lines.back().push_back(&h);
    used += w + 2;
  }
  return lines;
}

}  // namespace

int keyBarTop(App& app, const std::vector<Hint>& hints, bool small) {
  const Bar& bar = barFor(small);
  const int lines = int(barLines(app, bar, hints).size());
  return lines ? kHeight - lines * bar.lineHigh - (small ? 3 : 7) : kHeight;
}

void drawKeyBar(App& app, const std::vector<Hint>& hints, bool small) {
  Canvas& c = app.canvas;
  const Bar& bar = barFor(small);
  const auto lines = barLines(app, bar, hints);
  if (lines.empty()) return;
  const int top = app.bottom();
  c.fill(0, top, kWidth, kHeight - top, app.colors.keyBar);
  c.fill(0, top, kWidth, 1, app.colors.separator);
  for (size_t n = 0; n < lines.size(); n++) {
    const int y = top + bar.pad + int(n) * bar.lineHigh, baseline = y + (bar.keyHigh + bar.font.cap + 1) / 2;
    int total = 0;
    for (const Hint* h : lines[n]) total += hintWidth(app, bar, *h);
    // Spread evenly: half a gap at each end.
    const int gap = std::max(2, (kWidth - total) / int(lines[n].size()));
    int x = std::max(0, (kWidth - total - gap * int(lines[n].size() - 1)) / 2);
    for (const Hint* h : lines[n]) {
      const int w = capWidth(app, bar, *h);
      c.card(x, y, w, bar.keyHigh, small ? 4 : 5, app.colors.card, app.colors.keyBorder);
      if (std::string(h->key) == "`") drawBacktick(app, x + w / 2 - 3, y + bar.keyHigh / 2 - 3, app.colors.text);
      else c.text(bar.font, h->key, x + w / 2, baseline, app.colors.text, Align::Center);
      c.text(bar.font, h->label, x + w + 3, baseline, app.colors.text);
      x += hintWidth(app, bar, *h) + gap;
    }
  }
}

void drawProgress(App& app, int x, int y, int w, int h, float share, uint16_t on, uint16_t off) {
  app.canvas.fill(x, y, w, h, off);
  if (share > 0) app.canvas.fill(x, y, std::min(w, std::max(3, int(w * share))), h, on);
}

void drawSmallScreen(App& app, const Status& status, const std::vector<Hint>& hints, int battery) {
  Canvas& c = app.canvas;
  c.fill(0, 0, kSmallWidth, kSmallHeight, app.colors.background);
  int room = kSmallWidth - 8;
  if (battery >= 0) {
    const std::string level = std::to_string(battery) + "%";
    const int w = c.text(F15B, level, kSmallWidth - 4, 15, app.colors.text, Align::Right);
    const int x = kSmallWidth - 4 - w - 27;
    c.card(x, 4, 22, 12, 2, app.colors.background, app.colors.text);
    c.fill(x + 22, 7, 2, 6, app.colors.text);
    c.fill(x + 2, 6, std::max(1, 18 * std::min(100, battery) / 100), 8, battery <= 15 ? app.colors.danger : app.colors.text);
    room = x - 10;
  }
  c.textFit(F15B, status.title.empty() ? "Flag Hunter" : status.title, 4, 15, app.colors.text2, room);
  c.fill(0, 20, kSmallWidth, 1, app.colors.separator);

  // The keys, in as many lines as they need, at the bottom.
  std::vector<std::vector<const Hint*>> lines;
  auto widthOf = [&](const Hint& h) {
    return std::max(18, c.width(F14B, h.key) + 8) + 4 + c.width(F14B, h.label);
  };
  int used = 0;
  for (const auto& h : hints) {
    const int w = widthOf(h);
    if (lines.empty() || used + 8 + w > kSmallWidth - 4) lines.push_back({}), used = 0;
    lines.back().push_back(&h);
    used += w + 8;
  }
  const int keysTop = kSmallHeight - int(lines.size()) * 21;
  for (size_t n = 0; n < lines.size(); n++) {
    const int y = keysTop + int(n) * 21;
    int x = 4;
    for (const Hint* h : lines[n]) {
      const int cap = std::max(18, c.width(F14B, h->key) + 8);
      c.card(x, y, cap, 18, 4, app.colors.card, app.colors.keyBorder);
      if (std::string(h->key) == "`") drawBacktick(app, x + cap / 2 - 3, y + 6, app.colors.text);
      else c.text(F14B, h->key, x + cap / 2, y + 14, app.colors.text, Align::Center);
      c.text(F14B, h->label, x + cap + 4, y + 14, app.colors.text);
      x += widthOf(*h) + 8;
    }
  }

  // The middle: what's going on.
  int y = 22;
  if (!status.big.empty()) {
    const Font& font = c.width(F31, status.big) <= kSmallWidth - 8 ? F31 : F19B;
    if (keysTop - y >= 30) c.textFit(font, status.big, kSmallWidth / 2, y + 27, app.colors.text, kSmallWidth - 8, Align::Center);
    y += 33;
  }
  if (!status.line.empty() && keysTop - y >= 14) {
    c.textFit(F15B, status.line, kSmallWidth / 2, y + 13, app.colors.text, kSmallWidth - 8, Align::Center);
    y += 19;
  }
  if (status.timeLeft >= 0 && keysTop - y >= 8)
    drawProgress(app, 4, keysTop - 12, kSmallWidth - 8, 9, status.timeLeft,
                 status.timeLeft <= 1.0f / 6 ? app.colors.danger : app.colors.tint, app.colors.card);
}

void drawTabs(App& app, int active) {
  Canvas& c = app.canvas;
  auto pill = [&](int x, int w, const char* label, bool on) {
    c.round(x, 4, w, 29, 14, on ? app.colors.tint : app.colors.card);
    c.text(F15B, label, x + w / 2, 4 + (29 + F15B.cap + 1) / 2, on ? app.colors.onTint : app.colors.text, Align::Center);
  };
  pill(6, 90, "1 Learn", active == 0);
  pill(101, 118, "2 Favourites", active == 1);
  // On Favourites, / moves right: typing is what searches.
  pill(224, 90, active == 1 ? "a-z Search" : "/ Search", false);
}

void drawTitle(App& app, const std::string& title, const std::string& note) {
  Canvas& c = app.canvas;
  int room = kWidth - 24;
  if (!note.empty()) room -= c.textFit(F14, note, kWidth - 12, 26, app.colors.text2, 170, Align::Right) + 8;
  // A long title steps down in size before it's cut short.
  const Font& font = c.width(F22, title) <= room ? F22 : c.width(F19B, title) <= room ? F19B : F17B;
  c.textFit(font, title, 12, 29, app.colors.text, room);
}

void drawRow(App& app, int y, int h, bool selected) {
  if (selected) app.canvas.round(6, y, kWidth - 12, h, 8, app.colors.tint);
}

int drawPill(App& app, int x, int y, const std::string& label, uint16_t fill, uint16_t text, int h, const Font& font) {
  const int w = app.canvas.width(font, label) + 24;
  app.canvas.round(x, y, w, h, h / 2, fill);
  app.canvas.text(font, label, x + 12, y + (h + font.cap + 1) / 2, text);
  return w;
}

int tagWidth(App& app, const std::string& label) { return app.canvas.width(F13, label) + 18; }

int drawTag(App& app, const std::string& label, uint16_t fill, uint16_t text, int right, int y) {
  const int w = tagWidth(app, label);
  app.canvas.fill(right - w, y, w, 21, fill);
  app.canvas.text(F13, label, right - w / 2, y + (21 + F13.cap + 1) / 2, text, Align::Center);
  return w;
}

static const char* const kLevelNames[] = {"KNOWN", "REGIONAL", "NICHE", "DEEP CUT", "SINGULAR"};

int levelTagWidth(App& app, int level) {
  return level < 1 || level > 5 ? 0 : tagWidth(app, kLevelNames[level - 1]);
}

int drawLevelTag(App& app, int level, int right, int y) {
  if (level < 1 || level > 5) return 0;
  const uint16_t fills[] = {kGrey300, kGrey500, kGrey700, kSable, kOr};
  const uint16_t texts[] = {kSable, kSable, kWhite, kOr, kSable};
  return drawTag(app, kLevelNames[level - 1], fills[level - 1], texts[level - 1], right, y);
}

void drawLadder(App& app, int x, int y, int level, int dash, uint16_t on, uint16_t off) {
  for (int i = 0; i < 5; i++) app.canvas.fill(x + i * (dash + 2), y, dash, 3, i < level ? on : off);
}

static void drawBitmap(App& app, const char* const* rows, int count, int x, int y, uint16_t color) {
  for (int r = 0; r < count; r++)
    for (int i = 0; rows[r][i]; i++)
      if (rows[r][i] == '#') app.canvas.pixel(x + i, y + r, color);
}

void drawHeart(App& app, int x, int y, bool filled, uint16_t color) {
  static const char* const full[] = {"  ###   ###  ", " ##### ##### ", "#############", "#############",
                                     "#############", " ########### ", "  #########  ", "   #######   ",
                                     "    #####    ", "     ###     ", "      #      "};
  static const char* const open[] = {"  ###   ###  ", " #   # #   # ", "#     #     #", "#           #",
                                     "#           #", " #         # ", "  #       #  ", "   #     #   ",
                                     "    #   #    ", "     # #     ", "      #      "};
  drawBitmap(app, filled ? full : open, 11, x, y, color);
}

void drawTick(App& app, int x, int y, uint16_t color) {
  for (int k = 0; k < 2; k++) {
    app.canvas.line(x, y + 4 + k, x + 3, y + 7 + k, color);
    app.canvas.line(x + 3, y + 7 + k, x + 10, y + k, color);
  }
}

void drawCross(App& app, int x, int y, uint16_t color) {
  for (int k = 0; k < 2; k++) {
    app.canvas.line(x + k, y, x + 7 + k, y + 7, color);
    app.canvas.line(x + 7 + k, y, x + k, y + 7, color);
  }
}

void drawBacktick(App& app, int x, int y, uint16_t color) {
  for (int i = 0; i < 6; i++) app.canvas.fill(x + i, y + i, 2, 2, color);
}

void drawChevron(App& app, int x, int y, uint16_t color) {
  for (int k = 0; k < 2; k++) {
    app.canvas.line(x + k, y + 1, x + 3 + k, y + 4, color);
    app.canvas.line(x + 3 + k, y + 4, x + k, y + 7, color);
  }
}

void drawLock(App& app, int x, int y, uint16_t color) {
  app.canvas.fill(x, y + 5, 10, 8, color);
  app.canvas.fill(x + 2, y + 1, 2, 4, color);
  app.canvas.fill(x + 6, y + 1, 2, 4, color);
  app.canvas.fill(x + 3, y, 4, 2, color);
}

std::string flagNumber(int rank) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "No. %04d", rank);
  return buffer;
}

void drawFieldCard(App& app, int flag, int x, int y, int w, int h, int flagW, int flagH) {
  if (flag < 0) {
    app.canvas.round(x, y, w, h, 9, app.colors.specimen);
    return;
  }
  app.canvas.round(x, y, w, h, 9, app.flag(flag).tone);
  app.drawFlag(flag, x + (w - flagW) / 2, y + (h - flagH) / 2, flagW, flagH, 2);
}

int scrollFor(int selected, int first, int visible, int count) {
  if (selected < first) first = selected;
  if (selected >= first + visible) first = selected - visible + 1;
  return std::max(0, std::min(first, count - visible));
}

void drawScrollMarks(App& app, int first, int visible, int count, int y0, int y1) {
  if (count <= visible) return;
  int h = y1 - y0, bar = std::max(12, h * visible / count);
  app.canvas.round(316, y0 + (h - bar) * first / (count - visible), 3, bar, 1, app.colors.keyBorder);
}

}  // namespace fh

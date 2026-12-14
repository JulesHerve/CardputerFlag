#include "ui.h"

#include <algorithm>
#include <cstdio>

namespace fh {

static const char* const kTabs[] = {"1 Learn", "2 Favourites"};

void drawTabBar(App& app, int active) {
  if (app.guiding()) return;
  Canvas& c = app.canvas;
  c.fill(0, kBarTop - 2, kWidth, kHeight - kBarTop + 2, app.colors.card);
  c.fill(0, kBarTop - 2, kWidth, 1, app.colors.separator);
  for (int i = 0; i < 2; i++) {
    int centre = 60 + i * 120, w = c.width(F7B, kTabs[i]);
    if (i == active) c.round(centre - w / 2 - 6, 119, w + 12, 15, 7, app.colors.tint);
    c.text(F7B, kTabs[i], centre, 130, i == active ? app.colors.onTint : app.colors.text2, Align::Center);
  }
}

void drawBacktick(App& app, int x, int y, uint16_t color) {
  for (int i = 0; i < 4; i++) {
    app.canvas.pixel(x + i, y + i, color);
    app.canvas.pixel(x + i + 1, y + i, color);
  }
}

void drawHints(App& app, const std::vector<Hint>& hints) {
  if (app.guiding()) return;
  Canvas& c = app.canvas;
  c.fill(0, kBarTop, kWidth, kHeight - kBarTop, app.colors.card);
  c.fill(0, kBarTop, kWidth, 1, app.colors.separator);
  int total = 0;
  auto capWidth = [&](const Hint& h) { return std::max(9, c.width(F6B, h.key) + 5); };
  for (const auto& h : hints) total += capWidth(h) + 3 + c.width(F6, h.label);
  int gap = hints.size() > 1 ? std::max(3, std::min(9, (236 - total) / int(hints.size() - 1))) : 0;
  int x = (kWidth - total - gap * int(hints.size() - 1)) / 2;
  for (const auto& h : hints) {
    int w = capWidth(h);
    c.card(x, 120, w, 13, 3, app.colors.card, app.colors.text3);
    if (std::string(h.key) == "`") drawBacktick(app, x + w / 2 - 2, 124, app.colors.text);
    else c.text(F6B, h.key, x + w / 2, 130, app.colors.text, Align::Center);
    x += w + 3;
    x += c.text(F6, h.label, x, 130, app.colors.text2) + gap;
  }
}

void drawKeyGuide(App& app, const Guide& guide, int tab) {
  Canvas& c = app.canvas;
  c.clear(app.colors.background);
  int top = 28;
  if (tab >= 0) {
    for (int i = 0; i < 2; i++) {
      int x = 4 + i * 118;
      c.round(x, 2, 114, 23, 8, i == tab ? app.colors.tint : app.colors.card);
      c.text(F11B, kTabs[i], x + 57, 19, i == tab ? app.colors.onTint : app.colors.text2, Align::Center);
    }
  } else {
    c.text(F13, guide.title, 7, 18, app.colors.text);
    c.fill(6, 24, 228, 1, app.colors.separator);
  }

  const int count = int(guide.keys.size()), columns = count > 4 ? 2 : 1;
  const int rows = (count + columns - 1) / columns;
  const int h = std::min(27, (kHeight - top) / std::max(1, rows));
  const int width = kWidth / columns, cap = columns == 1 ? 64 : 46;
  for (int i = 0; i < count; i++) {
    const Hint& hint = guide.keys[i];
    const int x = 5 + (i % columns) * width, y = top + (i / columns) * h, middle = y + h / 2;
    c.card(x, y + 1, cap, h - 3, 5, app.colors.card, app.colors.text3);
    if (std::string(hint.key) == "`") {
      // The key itself, at twice the hint bar's size.
      for (int k = 0; k < 4; k++) c.fill(x + cap / 2 - 5 + 2 * k, middle - 5 + 2 * k, 4, 2, app.colors.text);
    } else {
      const Font& font = c.width(F11B, hint.key) <= cap - 6 ? F11B : F9B;
      c.textFit(font, hint.key, x + cap / 2, middle + font.cap / 2, app.colors.text, cap - 2, Align::Center);
    }
    const int room = width - cap - 12;
    const Font& font = columns == 1                         ? F13
                       : c.width(F9B, hint.label) <= room ? F9B
                                                          : F7B;
    c.textFit(font, hint.label, x + cap + 6, middle + font.cap / 2, app.colors.text, room);
  }
}

void drawTitle(App& app, const std::string& title, int maxWidth) {
  // A long title steps down in size before it's cut short.
  Canvas& c = app.canvas;
  const Font& font = c.width(F13, title) <= maxWidth ? F13 : c.width(F11B, title) <= maxWidth ? F11B : F9B;
  c.textFit(font, title, 7, 15, app.colors.text, maxWidth);
}

void drawCross(App& app, int x, int y, uint16_t color) {
  for (int i = 0; i < 5; i++) {
    app.canvas.pixel(x + i, y + i, color);
    app.canvas.pixel(x + 4 - i, y + i, color);
    app.canvas.pixel(x + i + 1, y + i, color, 7);
    app.canvas.pixel(x + 5 - i, y + i, color, 7);
  }
}

void drawClose(App& app, const std::string& after) {
  drawCross(app, 7, 4, app.colors.text);
  drawBacktick(app, 16, 3, app.colors.text);
  if (!after.empty()) app.canvas.text(F7B, after, 23, 12, app.colors.text);
}

int pillWidth(App& app, const std::string& label, const Font& font, int padding) {
  return app.canvas.width(font, label) + 2 * padding;
}

int drawPill(App& app, int x, int y, const std::string& label, bool filled, const Font& font, int h, int padding) {
  int w = pillWidth(app, label, font, padding);
  app.canvas.round(x, y, w, h, h / 2, filled ? app.colors.tint : app.colors.card);
  app.canvas.text(font, label, x + padding, y + (h + font.cap + 1) / 2, filled ? app.colors.onTint : app.colors.text);
  return w;
}

void drawTag(App& app, const std::string& label, uint16_t fill, uint16_t text, int right, int y) {
  Canvas& c = app.canvas;
  int w = c.width(F6B, label) + 11, x = right - w;
  c.fill(x, y, w, 12, fill);
  // The swallow tail: cut a notch out of the right edge.
  for (int i = 0; i < 12; i++) {
    float centre = i < 6 ? i + 0.5f : 11.5f - i;
    float depth = centre * 0.8f;
    int whole = int(depth);
    uint16_t under = c.data()[std::max(0, y + i) * kWidth + std::min(kWidth - 1, right)];
    for (int k = 0; k < whole; k++) c.pixel(right - 1 - k, y + i, under);
    c.pixel(right - 1 - whole, y + i, under, int((depth - whole) * 16));
  }
  c.text(F6B, label, x + 4, y + 10, text);
}

int drawLevelTag(App& app, int level, int right, int y) {
  if (level < 1 || level > 5) return 0;
  static const char* const names[] = {"KNOWN", "REGIONAL", "NICHE", "DEEP CUT", "SINGULAR"};
  const uint16_t fills[] = {kGrey300, kGrey500, kGrey700, kSable, kOr};
  const uint16_t texts[] = {kSable, kSable, kWhite, kOr, kSable};
  drawTag(app, names[level - 1], fills[level - 1], texts[level - 1], right, y);
  return app.canvas.width(F6B, names[level - 1]) + 11;
}

void drawLadder(App& app, int x, int y, int level, int dash, uint16_t on, uint16_t off) {
  for (int i = 0; i < 5; i++) app.canvas.round(x + i * (dash + 2), y, dash, 2, 1, i < level ? on : off);
}

void drawPlay(App& app, int x, int y, uint16_t color) { app.canvas.triangle(x, y, x + 6, y + 4, x, y + 8, color); }

void drawHeart(App& app, int x, int y, bool filled, uint16_t color) {
  static const char* const full[] = {" ## ## ", "#######", "#######", " ##### ", "  ###  ", "   #   "};
  static const char* const open[] = {" ## ## ", "#  #  #", "#     #", " #   # ", "  # #  ", "   #   "};
  for (int r = 0; r < 6; r++)
    for (int i = 0; i < 7; i++)
      if ((filled ? full : open)[r][i] == '#') app.canvas.pixel(x + i, y + r, color);
}

void drawTick(App& app, int x, int y, uint16_t color) {
  app.canvas.line(x, y + 3, x + 2, y + 5, color);
  app.canvas.line(x + 2, y + 5, x + 6, y + 1, color);
  app.canvas.line(x, y + 2, x + 2, y + 4, color);
  app.canvas.line(x + 2, y + 4, x + 6, y, color);
}

void drawLock(App& app, int x, int y, uint16_t color) {
  app.canvas.fill(x, y + 3, 6, 5, color);
  app.canvas.fill(x + 1, y + 1, 1, 2, color);
  app.canvas.fill(x + 4, y + 1, 1, 2, color);
  app.canvas.fill(x + 2, y, 2, 1, color);
}

uint16_t fieldInk(App& app, int flag) { return app.flag(flag).inkText ? kSable : kWhite; }

std::string flagNumber(int rank) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "No. %04d", rank);
  return buffer;
}

void drawFieldCard(App& app, int flag, int x, int y, int w, int h, int flagW, int flagH, int flagTop) {
  if (flag < 0) {
    app.canvas.round(x, y, w, h, 5, app.colors.specimen);
    return;
  }
  app.canvas.round(x, y, w, h, 5, app.flag(flag).tone);
  int fx = x + (w - flagW) / 2, fy = flagTop >= 0 ? flagTop : y + (h - flagH) / 2;
  app.drawFlag(flag, fx, fy, flagW, flagH);
}

int drawFlagName(App& app, const std::string& name, int x, int y, int width, uint16_t color) {
  Canvas& c = app.canvas;
  if (c.width(F11B, name) <= width) {
    c.text(F11B, name, x, y + 12, color);
    return 16;
  }
  auto two = c.wrap(F9B, name, width);
  const Font& font = two.size() <= 2 ? F9B : F7B;
  auto lines = two.size() <= 2 ? two : c.wrap(F7B, name, width);
  int step = two.size() <= 2 ? 14 : 12, count = std::min(3, int(lines.size()));
  for (int i = 0; i < count; i++) {
    std::string line = lines[i];
    if (i == 2 && lines.size() > 3) line += " " + lines[3];
    c.textFit(font, line, x, y + step - 3 + i * step, color, width);
  }
  return count * step + 1;
}

int scrollFor(int selected, int first, int visible, int count) {
  if (selected < first) first = selected;
  if (selected >= first + visible) first = selected - visible + 1;
  return std::max(0, std::min(first, count - visible));
}

void drawScrollMarks(App& app, int first, int visible, int count, int y0, int y1) {
  if (count <= visible) return;
  int h = y1 - y0, bar = std::max(8, h * visible / count);
  app.canvas.round(236, y0 + (h - bar) * first / (count - visible), 2, bar, 1, app.colors.text3);
}

}  // namespace fh

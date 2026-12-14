#include "ui.h"

#include <algorithm>
#include <cstdio>

namespace fh {

namespace {

constexpr int kKeyHigh = 21, kLineHigh = 24;

int capWidth(App& app, const Hint& h) { return std::max(23, app.canvas.width(F14B, h.key) + 8); }
int hintWidth(App& app, const Hint& h) { return capWidth(app, h) + 3 + app.canvas.width(F14B, h.label); }

/** The keys split into lines that fit the screen's width. */
std::vector<std::vector<const Hint*>> barLines(App& app, const std::vector<Hint>& hints) {
  std::vector<std::vector<const Hint*>> lines;
  int used = 0;
  for (const auto& h : hints) {
    int w = hintWidth(app, h);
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

int keyBarTop(App& app, const std::vector<Hint>& hints) {
  const int lines = int(barLines(app, hints).size());
  return lines ? kHeight - lines * kLineHigh - 7 : kHeight;
}

void drawKeyBar(App& app, const std::vector<Hint>& hints) {
  Canvas& c = app.canvas;
  const auto lines = barLines(app, hints);
  if (lines.empty()) return;
  const int top = app.bottom();
  c.fill(0, top, kWidth, kHeight - top, app.colors.keyBar);
  c.fill(0, top, kWidth, 1, app.colors.separator);
  for (size_t n = 0; n < lines.size(); n++) {
    const int y = top + 5 + int(n) * kLineHigh, baseline = y + (kKeyHigh + F14B.cap + 1) / 2;
    int total = 0;
    for (const Hint* h : lines[n]) total += hintWidth(app, *h);
    // Spread evenly: half a gap at each end.
    const int gap = std::max(2, (kWidth - total) / int(lines[n].size()));
    int x = std::max(0, (kWidth - total - gap * int(lines[n].size() - 1)) / 2);
    for (const Hint* h : lines[n]) {
      const int w = capWidth(app, *h);
      c.card(x, y, w, kKeyHigh, 5, app.colors.card, app.colors.keyBorder);
      if (std::string(h->key) == "`") drawBacktick(app, x + w / 2 - 3, y + 7, app.colors.text);
      else c.text(F14B, h->key, x + w / 2, baseline, app.colors.text, Align::Center);
      c.text(F14B, h->label, x + w + 3, baseline, app.colors.text);
      x += hintWidth(app, *h) + gap;
    }
  }
}

void drawTabs(App& app, int active, bool search) {
  Canvas& c = app.canvas;
  auto pill = [&](int x, int w, const char* label, bool on) {
    c.round(x, 4, w, 29, 14, on ? app.colors.tint : app.colors.card);
    c.text(F15B, label, x + w / 2, 4 + (29 + F15B.cap + 1) / 2, on ? app.colors.onTint : app.colors.text, Align::Center);
  };
  if (search) {
    pill(6, 90, "1 Learn", active == 0);
    pill(101, 118, "2 Favourites", active == 1);
    pill(224, 90, "/ Search", false);
  } else {
    pill(6, 132, "1 Learn", active == 0);
    pill(143, 171, "2 Favourites", active == 1);
  }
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

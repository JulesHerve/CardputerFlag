// Pieces the screens share: the tabs, the key bar, rows, pills, level tags, the depth ladder
// and flags on their colour fields. Positions are the screen design's, in screen pixels.
#pragma once
#include <string>
#include <vector>

#include "app.h"

namespace fh {

/** Where the key bar starts for these keys: one line, two, or (with none) off the screen. */
int keyBarTop(App& app, const std::vector<Hint>& hints, bool small = false);
void drawKeyBar(App& app, const std::vector<Hint>& hints, bool small = false);

constexpr int kSmallWidth = 240, kSmallHeight = 135;
/** The Cardputer's own screen: what's going on, the battery and the keys that work. */
void drawSmallScreen(App& app, const Status& status, const std::vector<Hint>& hints, int battery);
/** A bar filled to `share` of its width. */
void drawProgress(App& app, int x, int y, int w, int h, float share, uint16_t on, uint16_t off);

/** The pills along the top of a tab: the two tabs and how to search. */
void drawTabs(App& app, int active);
/** A screen's title, top left, with an optional note at the right. */
void drawTitle(App& app, const std::string& title, const std::string& note = "");

/** A list row's background: the accent when selected. */
void drawRow(App& app, int y, int h, bool selected);
/** A rounded button or chip. Returns its width. `x` is the left edge. */
int drawPill(App& app, int x, int y, const std::string& label, uint16_t fill, uint16_t text, int h = 28,
             const Font& font = F15B);

/** A rectangular tag ending at `right`. Returns its width. */
int drawTag(App& app, const std::string& label, uint16_t fill, uint16_t text, int right, int y);
int tagWidth(App& app, const std::string& label);
/** The tag for a level of nicheness. Returns its width (0 for none). */
int drawLevelTag(App& app, int level, int right, int y);
int levelTagWidth(App& app, int level);

/** Five dashes, `level` of them filled. */
void drawLadder(App& app, int x, int y, int level, int dash, uint16_t on, uint16_t off);

void drawHeart(App& app, int x, int y, bool filled, uint16_t color);  // 13x11
void drawTick(App& app, int x, int y, uint16_t color);                // 11x9
void drawCross(App& app, int x, int y, uint16_t color);               // 9x9
void drawBacktick(App& app, int x, int y, uint16_t color);            // 7x7
void drawChevron(App& app, int x, int y, uint16_t color);             // 4x9
void drawLock(App& app, int x, int y, uint16_t color);                // 10x13

/** The flag's colour field as a card, with the flag framed in white in its middle. */
void drawFieldCard(App& app, int flag, int x, int y, int w, int h, int flagW, int flagH);
std::string flagNumber(int rank);

/** A list's first visible row, kept so that `selected` is on screen. */
int scrollFor(int selected, int first, int visible, int count);
void drawScrollMarks(App& app, int first, int visible, int count, int y0, int y1);

}  // namespace fh

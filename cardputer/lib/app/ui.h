// Pieces the screens share: the tab bar and key hints, pills, level tags, the depth ladder
// and flags on their colour fields. Positions are the mockups' (4x) divided by four.
#pragma once
#include <string>
#include <vector>

#include "app.h"

namespace fh {

constexpr int kBarTop = 118;  // the tab bar or key hints start here

void drawBacktick(App& app, int x, int y, uint16_t color);
void drawTabBar(App& app, int active);
void drawHints(App& app, const std::vector<Hint>& hints);
/** The small screen's page: the tabs or the screen's name, then each key in large text. */
void drawKeyGuide(App& app, const Guide& guide, int tab);
void drawTitle(App& app, const std::string& title, int maxWidth = 226);
/** The quiz-style header: close mark on the left. */
void drawClose(App& app, const std::string& after = "");

/** A rounded button or chip. Returns its width. `x` is the left edge. */
int drawPill(App& app, int x, int y, const std::string& label, bool filled, const Font& font = F7B, int h = 15,
             int padding = 6);
int pillWidth(App& app, const std::string& label, const Font& font = F7B, int padding = 6);

/** The swallow-tailed level tag, ending at `right`. Returns its width. */
int drawLevelTag(App& app, int level, int right, int y);
void drawTag(App& app, const std::string& label, uint16_t fill, uint16_t text, int right, int y);

/** Five dashes, `level` of them filled. */
void drawLadder(App& app, int x, int y, int level, int dash, uint16_t on, uint16_t off);

void drawPlay(App& app, int x, int y, uint16_t color);   // a small "play" triangle, 6x7
void drawHeart(App& app, int x, int y, bool filled, uint16_t color);  // 7x6
void drawTick(App& app, int x, int y, uint16_t color);   // 7x6
void drawCross(App& app, int x, int y, uint16_t color);  // 5x5
void drawLock(App& app, int x, int y, uint16_t color);   // 6x8

/** The flag's colour field as a card, with the flag framed in its middle. */
void drawFieldCard(App& app, int flag, int x, int y, int w, int h, int flagW, int flagH, int flagTop = -1);
/** "No. 0188" in the field's ink colour. */
uint16_t fieldInk(App& app, int flag);
std::string flagNumber(int rank);

/** A flag's name in up to three lines, as large as fits. Returns the lines' total height. */
int drawFlagName(App& app, const std::string& name, int x, int y, int width, uint16_t color);

/** A list's first visible row, kept so that `selected` is on screen. */
int scrollFor(int selected, int first, int visible, int count);
void drawScrollMarks(App& app, int first, int visible, int count, int y0, int y1);

}  // namespace fh

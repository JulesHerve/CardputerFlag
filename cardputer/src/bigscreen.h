// An external 2.8" 240x320 ILI9341 screen on the Cardputer ADV's 14-pin header.
// Wiring: VCC 5VOUT, GND, CS G5, RESET G3, D/C G6, SDI G14, SCK G40, LED G4,
// SDO not connected.
//
// It shares SCK and MOSI with the microSD card, so call begin() before SD.begin().
#pragma once
#include <cstdint>

namespace bigscreen {

void begin();

// Draws the top `rows` (a multiple of 3) of the app's 240 wide RGB565 canvas across
// the screen's width, centred, with a bar above and below in the colour of the
// canvas's left edge there.
void show(const uint16_t* canvas, int rows);

void brightness(int level);  // 0 to 255

}  // namespace bigscreen

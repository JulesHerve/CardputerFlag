// An external 2.8" 240x320 ILI9341 screen on the Cardputer ADV's 14-pin header.
// Wiring: VCC 5VOUT, GND, CS G5, RESET G3, D/C G6, SDI G14, SCK G40, LED G4,
// SDO not connected.
//
// It shares SCK and MOSI with the microSD card, so call begin() before SD.begin().
#pragma once
#include <cstdint>

namespace bigscreen {

void begin();

// Draws `count` rows of RGB565, each 320 wide, from row `top` of the screen down.
void show(const uint16_t* rows, int top, int count);

void brightness(int level);  // 0 to 255

}  // namespace bigscreen

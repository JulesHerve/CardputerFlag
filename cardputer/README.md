# Flag Hunter Mini

The phone app in `flaggapp/`, on an M5Stack Cardputer ADV. The app there is the source of
truth: its logic is ported to C++ and tested against the TypeScript.

Done: the card export, Today, Learn, packs, flag pages, search, every quiz mode, flashcards,
the sprint, progress, favourites and achievements. Not yet: the Atlas tab's progress maps,
and Friends and phone pairing.

## Setting it up

1. Export the data: `python tools/export.py` (writes `sd/fh`, about 73 MB on the card).
2. Copy the `fh` folder to the top of a FAT32 microSD card and put it in the Cardputer.
3. Build and flash: `py -3.12 -m platformio run -t upload`.

Flashing replaces whatever is on the device. To keep it, read the flash first and keep the
file out of git (it may hold Wi-Fi details):

    esptool.py --port COM3 read_flash 0 0x800000 backup/original-firmware.bin

If the computer can't talk to the board, switch it off, hold `G0`, plug in USB, then let go.

Without a card reader, `python tools/device.py --port COM3 card` copies the data over USB.

## The big screen

An ILI9341 2.8" 240x320 SPI module on the 14-pin header shows the app 320x180, with a bar
above and below. The small screen shows the same picture. Touch is not used.

| Display pin | Cardputer ADV (header pin) |
| --- | --- |
| VCC | 5VOUT (6) |
| GND | GND (4) |
| CS | G5 (13) |
| RESET | G3 (1) |
| D/C | G6 (5) |
| SDI (MOSI) | G14 (9) |
| SCK | G40 (7) |
| LED | G4 (3) |
| SDO (MISO) | not connected |

It shares SCK and MOSI with the microSD card. The driver and pins are in
`src/bigscreen.cpp`; if long wires give a speckled or blank picture, lower `freq_write` there.

## Keys

| Key | Does |
| --- | --- |
| `1`-`5` | Today, Learn, Atlas, Favourites, Friends |
| `;` `.` / `,` `/` | up, down / left, right |
| `ok` | select |
| `` ` `` | back |
| `0` | settings (from any tab): light or dark, sound on or off (off unless switched on), brightness, idle screen, clock, time zone |
| `.` | your niches (on Today); `N` chooses them |
| `/` | search (on Learn) |
| `F` `S` | favourite, save a picture to `/fh/share` |
| `L` `P` | lookalikes, packs (on a flag page) |
| `O` `I` `R` | sort, invert, reset progress (on a pack) |
| `U` `D` `A` `R` | unfold, by depth, awards, rarest (on Favourites) |
| `1`-`4` | answer a quiz, or rate a flashcard |
| `tab` | hint when typing; complete a name in Flag Hunt |
| `+` `-` `0` | zoom in, out, reset (Find on Map) |

While a text box has the cursor, letters are text. Hold `fn` to use the arrows there.

The clock has no battery of its own: set it under settings, by hand or over Wi-Fi (the
password is stored on the device, never on the card). Streaks and the flag of the day need it.

`sd/fh` is in this repo as built, so step 1 is only needed after the app's flags change.
`SPEC.md` is the original build brief.

## Developing

    python test/run.py                     the app's test cases and 108,000 comparisons with it
    python tools/test_export.py            the export
    python sim/run.py keys.txt shots/      run the screens on the computer and save pictures
    python tools/device.py ping|shot|keys|time|bench

`sim/sim_main.cpp` lists the script commands. The text sizes are in `tools/make_fonts.py`;
they are bigger than the phone mockups', to be readable on the real screen. Every pack is
open; building with `-DFH_UNLOCK_ALL=0` locks the paid ones.

Code: `lib/core` (logic ported from `flaggapp/src/lib`, and the card reader), `lib/app`
(screens, drawn into a 240x135 picture), `src/main.cpp` and `src/bigscreen.cpp` (the hardware).

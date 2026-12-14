# Flag Hunter Mini

The phone app in `flaggapp/`, on an M5Stack Cardputer ADV. The app there is the source of
truth: its logic is ported to C++ and tested against the TypeScript.

It has two tabs, Learn and Favourites: packs, flag pages, search, every quiz mode,
flashcards, the sprint, progress and achievements. The phone app's Today (flag of the day,
daily challenge, niches), Atlas and Friends are left out.

## Setting it up

1. Export the data: `python tools/export.py` (writes `sd/fh`, about 73 MB on the card).
2. Copy the `fh` folder to the top of a FAT32 microSD card and put it in the Cardputer.
3. Build and flash: `py -3.12 -m platformio run -t upload`.

Flashing replaces whatever is on the device. To keep it, read the flash first and keep the
file out of git (it may hold Wi-Fi details):

    esptool.py --port COM3 read_flash 0 0x800000 backup/original-firmware.bin

If the computer can't talk to the board, switch it off, hold `G0`, plug in USB, then let go.

Without a card reader, `python tools/device.py --port COM3 card` copies the data over USB.

## The screen

The app is drawn for an ILI9341 2.8" 240x320 SPI module on the 14-pin header, used on its
side (320x240). The keys that work on each screen are listed along the bottom; "Key hints" in
settings turns that bar off. Touch is not used.

The Cardputer's own screen stays off. If the big one isn't connected, press `G0` to get a
shrunken copy on the small one until the next restart.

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
| `1` `2` | Learn, Favourites |
| `;` `.` / `,` `/` | up, down / left, right |
| `ok` | select |
| `` ` `` | back |
| `0` | settings (from any tab): light or dark, sound on or off (off unless switched on), key hints, brightness, idle screen, clock, time zone |
| `/` | search (on Learn) |
| `G0` | turn the small screen's copy on or off |
| `F` `S` | favourite, save a picture to `/fh/share` |
| `L` `P` | lookalikes, packs (on a flag page) |
| `O` `I` `R` | sort, invert, reset progress (on a pack) |
| `U` `D` `A` `R` | unfold, by depth, awards, rarest (on Favourites) |
| `1`-`4` | answer a quiz, or rate a flashcard |
| `tab` | hint when typing; complete a name in Flag Hunt |
| `+` `-` `0` | zoom in, out, reset (Find on Map) |

While a text box has the cursor, letters are text. Hold `fn` to use the arrows there.

The clock has no battery of its own: set it under settings, by hand or over Wi-Fi (the
password is stored on the device, never on the card). Quizzes and flashcards ask for it.

`sd/fh` is in this repo as built, so step 1 is only needed after the app's flags change.
`SPEC.md` is the original build brief.

## Developing

    python test/run.py                     the app's test cases and 108,000 comparisons with it
    python tools/test_export.py            the export
    python sim/run.py keys.txt shots/      run the screens on the computer and save pictures
    python tools/device.py ping|shot|keys|time|bench

`sim/sim_main.cpp` lists the script commands. The text sizes are in `tools/make_fonts.py`.
The flag images on the card are at most 104x70, so the biggest flags on screen are enlarged
from that. Every pack is open; building with `-DFH_UNLOCK_ALL=0` locks the paid ones.

Code: `lib/core` (logic ported from `flaggapp/src/lib`, and the card reader), `lib/app`
(screens, drawn 320x240 in three 80-row strips, as there's no room for the whole picture), `src/main.cpp` and `src/bigscreen.cpp` (the hardware).

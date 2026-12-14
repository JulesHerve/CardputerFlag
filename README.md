# Flag Hunter Mini

A flag-learning game for the **M5Stack Cardputer ADV** with a 2.8" screen: 3,457 flags in 120 packs,
from the countries of the world down to municipalities, pirate flags and heads of state. It works
with no phone, account or internet. C++ and PlatformIO.

![Six screens: Learn, a flag's page in the dark theme, naming a flag, typing a name, the map and Favourites](docs/screens.png)

- **Learn** by category and pack, with flashcards, five quiz games and a 60-second sprint.
- **Keep** your favourites, and see how niche your collection is.
- **Search** any flag, place or pack by typing.

Every feature is listed in [docs/features.pdf](docs/features.pdf), and every key in
[docs/controls.pdf](docs/controls.pdf).

## What you need

- An M5Stack Cardputer ADV (ESP32-S3, 8 MB flash, no PSRAM).
- An ILI9341 2.8" 240x320 SPI display module, and wires to the 14-pin header.
- A FAT32 microSD card. The flags take about 73 MB.
- A computer with Python and PlatformIO (`pip install platformio`).

## Screen and wiring

The app is drawn for the display on its side (320x240). The keys that work on each screen are
listed along the bottom; "Key hints" in settings turns that bar off. Touch is not used.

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

## Installing

1. Copy the [`sd/fh`](sd/fh) folder to the top of the microSD card and put it in the Cardputer.
2. Plug in the Cardputer and run `python -m platformio run -t upload`.

Flashing replaces whatever is on the device. To keep it, read the flash first and keep the
file out of git (it may hold Wi-Fi details):

    esptool.py --port COM3 read_flash 0 0x800000 backup/original-firmware.bin

If the computer can't talk to the board, switch it off, hold `G0`, plug in USB, then let go.
Without a card reader, `python tools/device.py --port COM3 card` copies the flags over USB.

The clock has no battery of its own: set it under settings, by hand or over Wi-Fi (the
password is stored on the device, never on the card). Quizzes and flashcards ask for it.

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
| `P` | packs (on a flag page) |
| `O` `I` `R` | sort, invert, reset progress (on a pack) |
| `U` `D` `R` | unfold, by depth, rarest (on Favourites) |
| `1`-`4` | answer a quiz, or rate a flashcard |
| `tab` | hint when typing; complete a name in Flag Hunt |
| `+` `-` `0` | zoom in, out, reset (Find on Map) |

While a text box has the cursor, letters are text. Hold `fn` to use the arrows there.

The clock has no battery of its own: set it under settings, by hand or over Wi-Fi (the
password is stored on the device, never on the card). Quizzes and flashcards ask for it.

## Developing

    python sim/run.py keys.txt shots/      run the screens on the computer and save pictures
    python tools/device.py ping|shot|keys|time|bench

`sim/sim_main.cpp` lists the script commands. The simulator needs a C++ compiler and Pillow.

Code: `lib/core` (the rules: reviews, quizzes, answer checking, and the card reader), `lib/app`
(screens, drawn 320x240 in three 80-row strips, as there's no room for the whole picture),
`src/main.cpp` and `src/bigscreen.cpp` (the hardware).

The flag data, the fonts and the rules come from the Flag Hunter phone app, which has its own
repository (`flagapp`). Building and flashing don't need it. Rebuilding the data or checking the
rules against it does: put a checkout next to this one, or point `FLAGAPP` at one.

    python tools/export.py         rebuild sd/fh after the app's flags change (see DATA.md)
    python tools/test_export.py    check sd/fh against the app
    python test/run.py             the app's test cases and 108,000 comparisons with it

The flag images are at most 104x70, so the biggest flags on screen are enlarged from that.
Every pack is open; building with `-DFH_UNLOCK_ALL=0` locks the paid ones.
[SPEC.md](SPEC.md) is the original build brief.

## Data & licences

- Boundaries: [Natural Earth](https://www.naturalearthdata.com), public domain.
- Country and territory flags: hampusborgos/country-flags (public domain, from Wikimedia Commons).
- Subdivision flags: amckenna41/iso3166-flags (MIT-licensed collection of Wikimedia Commons
  files; licences vary per file), plus a few from Wikimedia Commons via Wikidata.
- Font: [Bricolage Grotesque](https://fonts.google.com/specimen/Bricolage+Grotesque), SIL Open
  Font License 1.1.
- Disputed territories follow Natural Earth's de facto boundaries; showing a territory or
  flag is not an endorsement of any claim.

All rights reserved: see [LICENSE](LICENSE).

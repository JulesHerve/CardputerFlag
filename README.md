# Flag Hunter Mini

A flag-learning game for the **M5Stack Cardputer ADV** with a 2.8" screen: 3,457 flags in 120 packs,
from the countries of the world down to municipalities, pirate flags and heads of state. It works
with no phone, account or internet. C++ and PlatformIO.

![Six screens: Learn, a flag's page in the dark theme, naming a flag, typing a name, a pack and Favourites](docs/screens.png)

- **Learn** by category and pack, with flashcards, three quiz games and a 60-second sprint.
- **Keep** your favourites in a grid under the top bar; type to search them.
- **Search** any flag, place or pack by typing.
- **Find** a place on a map from its flag's page.
- **Read** a place's capital, population, area and local name, when its flag was adopted and what
  the colours mean, where those are known (`; .` on a flag page).

Every feature is listed in [docs/features.pdf](docs/features.pdf), and every key in
[docs/controls.pdf](docs/controls.pdf).

## What you need

- An M5Stack Cardputer ADV (ESP32-S3, 8 MB flash, no PSRAM).
- An ILI9341 2.8" 240x320 SPI display module, and wires to the 14-pin header.
- A FAT32 microSD card. The flags take about 125 MB.
- A computer with Python and PlatformIO (`pip install platformio`).

## Screen and wiring

The app is drawn for the display on its side (320x240). The keys that work on each screen are
listed along the bottom (except on Favourites); "Key hints" in settings turns that bar off. Touch is not used.

The Cardputer's own screen shows the battery, the keys that work, your score and streak during
a quiz and a countdown bar in the 60-second sprint. It can be turned off in settings. If the big
one isn't connected, press `G0` to get a shrunken copy on the small one until the next restart.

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

The clock has no battery of its own, and nothing needs it. Without a clock, each time the
Cardputer is switched on counts as one day for review dates, so quizzes and flashcards still
space out. Set the clock under settings, by hand or over Wi-Fi (the password is stored on the
device, never on the card), only to see the time and date on the idle screen and real days in
the review dates.

## Keys

| Key | Does |
| --- | --- |
| `1` `2` | Learn, Favourites |
| `;` `.` / `,` `/` | up, down / left, right |
| `ok` | select |
| `` ` `` | back |
| `0` | settings (from any tab): light or dark, accent colour, normal or large text, sound (off unless switched on), key hints, brightness, small screen, idle screen, clock, time zone |
| `/` | search (on Learn) |
| `a`-`z` | search your flags (on Favourites) |
| `G0` | turn the small screen's copy on or off |
| `M` | where the place is, on a map (on a flag page): arrows move, `-` `=` zoom, `ok` shows the whole pack |
| `F` `S` | favourite, save a picture as `/fh/share/<flag name>.bmp` (on a flag page) |
| `R` | reset progress (on a pack) |
| `1`-`4` | answer a quiz, or rate a flashcard |
| `tab` | hint when typing |

While a text box has the cursor, letters are text. Hold `fn` to use the arrows there.

## Idle screen

After a few minutes with no key pressed, a flag fills the screen with its name and a small clock
(shown once a clock is set). Settings can change this to the flag beside a big clock, and choose
how often a new flag comes up. It takes flags from your favourites when you have two or more.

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

    python tools/fetch_facts.py <cache>   refresh data/facts.json from Wikidata and Wikipedia
    python tools/export.py         rebuild sd/fh after the app's flags change (see DATA.md)
    python tools/test_export.py    check sd/fh against the app
    python test/run.py             the app's test cases and 108,000 comparisons with it

The flag images on the app's screens are at most 104x70, so bigger ones are enlarged from that.
The idle screen's full flag has its own larger pictures (`big.bin`).
Every pack is open; building with `-DFH_UNLOCK_ALL=0` locks the paid ones.
[SPEC.md](SPEC.md) is the original build brief.

## Data & licences

- Boundaries: [Natural Earth](https://www.naturalearthdata.com), public domain.
- Capitals, populations, areas and local names: [Wikidata](https://www.wikidata.org), CC0.
- Adoption years: the fact boxes of English Wikipedia's flag articles, else Wikidata.
- What colours and symbols mean: shortened excerpts from English Wikipedia articles, under
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Each names its article, in
  [`data/facts.json`](data/facts.json) and on the device, and stays under that licence.
- Country and territory flags: hampusborgos/country-flags (public domain, from Wikimedia Commons).
- Subdivision flags: amckenna41/iso3166-flags (MIT-licensed collection of Wikimedia Commons
  files; licences vary per file), plus a few from Wikimedia Commons via Wikidata.
- Font: [Bricolage Grotesque](https://fonts.google.com/specimen/Bricolage+Grotesque), SIL Open
  Font License 1.1.
- Disputed territories follow Natural Earth's de facto boundaries; showing a territory or
  flag is not an endorsement of any claim.

All rights reserved: see [LICENSE](LICENSE).

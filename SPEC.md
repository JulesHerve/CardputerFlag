# Flag Hunter Mini: build brief

> The brief the project started from, kept for reference. The app has changed since: [README.md](README.md)
> describes it as it is now. `flaggapp/` is the phone app, which lives in its own repository.

Build Flag Hunter for the M5Stack Cardputer ADV, in `cardputer/` in this repo. It should look and
behave like the phone app in `flaggapp/`. That app's code is the source of truth: where this brief
or a screenshot disagrees with it, follow the code and tell me.

## Hardware
ESP32-S3, 8 MB flash, no PSRAM. 240x135 screen. 56-key keyboard, no touch. microSD, speaker, Wi-Fi, BLE.

## Toolchain
C++ with PlatformIO and the M5Cardputer library. Check that the library version supports the ADV keyboard.

## Screens
`screens/*.png` show each screen at 4x (960x540 = 240x135). They are layout guides with sample
numbers and names, not real data. The Atlas map in them is a picture, not map data.

## Look
Colours from `flaggapp/src/theme.ts` (light and dark). Bricolage Grotesque as bitmap fonts.
Flag images, depth tags and colour fields (`flag-tones.json`) from the app. Text must be readable on the
real screen; if a screen is too small at true size, show me an alternative before changing it.

## Keys
1-5 tabs (Today, Learn, Atlas, Favourites, Friends). `;` `.` up and down, `,` `/` left and right,
ok to select, backtick to go back. `/` searches on Learn. Single-letter actions as on the screens.
Never trigger letter shortcuts while a text field has focus.

## Behaviour (port it, don't reinvent it)
- `src/lib/answerMatcher.ts`, `srs.ts`, `daily.ts`, `niche.ts`, `achievements.ts`, `quiz.ts`:
  port to C++ and reuse the cases in `src/lib/__tests__` so results match the phone.
- Flag of the day: same order as `tools/widget_data.mjs` exports.
- Game modes: Name the Flag, Pick the Flag, Type the Name, Find on Map, Flag Hunt, plus flashcards
  and the 60-second sprint.

## Data
Write `cardputer/tools/export.py`: read packs, flags, depth, tinctures, lookalikes and daily order from
the repo and write an SD card folder with images pre-sized for the screen and a compact index that fits
in RAM in pieces (no PSRAM). Fail loudly on any missing image or name.

## Changes forced by the hardware
- Atlas: simplified maps, keys to pan, zoom and pick.
- Sign-in: pair with the phone using a code. No purchases on the device; only read what the account owns.
- Widgets and notifications: an idle screen with flag of the day and streak; beeps.
- Sharing: QR code or save a picture to SD.
- Never put admin keys, service accounts or passwords in firmware or on the SD card.

## Milestones (stop after each and wait for me)
1. Export script, with a report of counts and SD size.
2. Today, Learn, pack and flag pages. Every flag opens in under 200 ms; measure it.
3. Quiz modes and progress, with the ported tests passing on the computer.
4. Atlas.
5. Friends and pairing. Propose the server changes and get my yes before touching Firebase.

Don't change anything in `flaggapp/`.

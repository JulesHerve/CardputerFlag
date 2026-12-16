# SD card data

```
python tools/export.py        # writes sd/fh/
python tools/test_export.py   # checks it against the app's data
```

Needs Python with Pillow, Node 22.15 or newer, and a checkout of the phone app's repo (`flagapp`), next to
this one or named by `FLAGAPP`. Copy the `fh` folder to the root of the
SD card.

The logic that decides orders and wording (lookalikes, tinctures, ratios, search folding,
Learn categories, sorting, flag of the day) is not rewritten: `tools/app_logic.mjs` runs
the app's own TypeScript.

## Files

All numbers are little-endian, except pixels. Each `.bin` table starts with a 12-byte
header (magic, format version, record size, record count). String fields are byte offsets
into a table of NUL-terminated UTF-8 strings, where offset 0 is the empty string. `0xFFFF`
means "none". The exact record layouts are the `struct` definitions in `export.py`.

| File | Holds | Loaded |
|---|---|---|
| `flags.bin`, `flags.str` | One record per image: name, ratio, packs it's in, image offsets and sizes, colour field, tinctures, depth, rank, home place, 4 lookalikes. The first `directory` records (see manifest) are the collectable flags, in the app's directory order | by record, on demand |
| `img_l.bin`, `img_m.bin`, `img_s.bin`, `img_t.bin` | Images fitted into 104×70, 64×42, 31×21 and 15×10. Big-endian RGB565, row by row; `0xF81F` is transparent (shaped flags only) | one image at a time |
| `big.bin` | Each image again, fitted into 320×240 for the idle screen: a record per image (offset, length, width, height), then the pixels run-length packed (see `pack_runs` in `export.py`) | one picture, a piece at a time |
| `packs.bin`, `packs.str` | The 120 packs: titles, notes, place wording, level, purchase tier | whole |
| `p/<pack number>.bin` | One pack's places, its Name and Nicheness orders, and its strings (largest about 21 KB) | while the pack is open |
| `cats.tsv` | Learn categories: id, title, 3 flags, packs in screen order | whole |
| `tinct.tsv` | Tincture names and swatch colours | whole |
| `search.tsv` | Folded "name pack-title" and flag number | streamed while searching |
| `daily.bin` | Flag of the day: entry `days since 2001-01-01` mod count, as (flag, pack, place) | one record |
| `pool.bin` | Daily challenge pool sorted by depth, one flag per name, as (flag, depth × 10) | streamed |
| `m/<pack number>.bin` | A mapped pack's outlines in hundredths of a degree (not read: the map game was removed) | one place at a time |
| `m/base.bin` | The world's land behind them, each polygon with its bounds | streamed |
| `f/<pack number>.bin` | What is known about a pack's places, from `data/facts.json`: where each place's text is, then the texts, seven lines each (capital, year adopted, population, area, local name, meaning, article) | one place at a time |
| `packflags.tsv` | Each pack's collectable flags, for Today's niche picks | streamed |
| `manifest.txt` | Counts, source commit, and each file's size and CRC32 | at start |

Depth is stored × 10. A flag's level comes from the unrounded value, as in `lib/niche.ts`.

The app no longer draws maps.

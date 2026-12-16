#!/usr/bin/env python3
"""Writes the Cardputer's SD card folder from the phone app's data.

Reads flaggapp/assets and (through app_logic.mjs) flaggapp/src/lib, and writes
sd/fh/. Copy that "fh" folder to the root of the SD card. The file layout is
described in DATA.md.

Any missing image, name or reference stops the export with a list of every problem, and
the previous output is left as it was.

    python tools/export.py            # needs Pillow and Node 22.15+
"""
from __future__ import annotations

import argparse
import json
import math
import re
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

from PIL import Image, ImageChops

from app_repo import app_repo

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent

FORMAT_VERSION = 1
# Flag image sizes: the box each is fitted into, keeping its proportions.
SIZES = [("l", 104, 70), ("m", 64, 42), ("s", 31, 21), ("t", 15, 10)]
BIG = (320, 240)  # the whole screen: the idle screen's full flag
KEY = 0xF81F  # "transparent" in the image files (only shaped flags use it)
NONE16 = 0xFFFF
CLUSTER = 32 * 1024  # usual FAT32 cluster on a microSD card

FLAG_REC = struct.Struct("<3I4I8BHBB9Bx4H4H")
REGION_REC = struct.Struct("<6IHHHBBxx")
PACK_REC = struct.Struct("<10IHHHBBBx")
HEADER = struct.Struct("<4sHHI")  # magic, format version, record size, record count
BIG_REC = struct.Struct("<IIHH")  # where the packed picture is in big.bin, its length, width, height
FACT_REC = struct.Struct("<II")  # where a place's facts are in its pack's file, and their length
FACTS = ROOT / "data" / "facts.json"  # written by fetch_facts.py


class Problems(list):
    def check(self, ok, message):
        if not ok:
            self.append(message)
        return ok


class Strings:
    """A table of NUL-terminated UTF-8 strings. Offset 0 is the empty string."""

    def __init__(self):
        self.data = bytearray(b"\0")
        self.seen = {"": 0}

    def add(self, text) -> int:
        text = text or ""
        if "\0" in text:
            raise ValueError(f"NUL in string {text!r}")
        if text not in self.seen:
            self.seen[text] = len(self.data)
            self.data += text.encode("utf-8") + b"\0"
        return self.seen[text]


def js_round(x: float) -> int:
    return math.floor(x + 0.5)


def rgb565(r, g, b) -> int:
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def tenths(value) -> int:
    if value is None:
        return NONE16
    scaled = js_round(value * 10)
    if abs(scaled - value * 10) > 1e-6:
        raise ValueError(f"score {value} has more than one decimal")
    return scaled


def fit(width, height, box_w, box_h):
    scale = min(box_w / width, box_h / height)
    return max(1, js_round(width * scale)), max(1, js_round(height * scale))


def pixels565(image: Image.Image, shaped: bool) -> bytes:
    """Big-endian RGB565 (the panel's own byte order), row by row."""
    out = bytearray()
    data = image.tobytes()  # RGBA
    for i in range(0, len(data), 4):
        r, g, b, a = data[i : i + 4]
        if shaped and a < 128:
            value = KEY
        else:
            if a < 255:  # over white, as the app's white mat shows it
                r, g, b = ((c * a + 255 * (255 - a) + 127) // 255 for c in (r, g, b))
            value = rgb565(r, g, b)
            if shaped and value == KEY:
                value = 0xF81E  # a real magenta must not turn transparent
        out += value.to_bytes(2, "big")
    return bytes(out)


def pixels565_fast(image: Image.Image, shaped: bool) -> bytes:
    """pixels565 for a large picture, done a channel at a time."""
    if not shaped:
        image = Image.alpha_composite(Image.new("RGBA", image.size, "white"), image)
    r, g, b, a = image.split()
    high = ImageChops.add(r.point(lambda v: v & 0xF8), g.point(lambda v: v >> 5))
    # One step short of full blue on shaped flags, so no real colour can read as transparent.
    low = ImageChops.add(g.point(lambda v: (v & 0x1C) << 3), b.point(lambda v: min(v >> 3, 30 if shaped else 31)))
    if shaped:
        clear = a.point(lambda v: 255 if v < 128 else 0)
        high.paste(KEY >> 8, mask=clear)
        low.paste(KEY & 0xFF, mask=clear)
    return Image.merge("LA", (high, low)).tobytes()


def pack_runs(data: bytes) -> bytes:
    """Two-byte pixels, run-length packed. A byte below 128 means that many plus one of the
    pixel that follows; from 128 up, that many less 127 pixels follow as they are."""
    out, loose = bytearray(), bytearray()

    def flush():
        for at in range(0, len(loose), 256):
            piece = loose[at : at + 256]
            out.append(127 + len(piece) // 2)
            out.extend(piece)
        loose.clear()

    for match in re.finditer(rb"(?s)(..)\1*", data):
        length = (match.end() - match.start()) // 2
        if length < 3:
            loose.extend(match.group())
            continue
        flush()
        while length:
            step = min(length, 128)
            out.append(step - 1)
            out.extend(match.group(1))
            length -= step
    flush()
    return bytes(out)


def amount(value: float) -> str:
    """A count or size, short enough for the flag page."""
    for scale, word in ((1e9, "billion"), (1e6, "million")):
        if value >= scale:
            return f"{value / scale:.3g} {word}"
    if value >= 100:
        return f"{round(value):,}"
    return f"{value:.3g}"


def fact_text(fact: dict) -> str:
    """A place's facts as the seven lines the flag page reads; a missing one is left empty."""
    population = area = ""
    if fact.get("population"):
        population = amount(fact["population"]) + (f" ({fact['counted']})" if fact.get("counted") else "")
    if fact.get("area"):
        area = amount(fact["area"]) + " km²"
    lines = [fact.get("capital", ""), str(fact.get("adopted", "")), population, area, fact.get("local", ""),
             fact.get("meaning", ""), fact.get("article", "")]
    return "\n".join(line.replace("\n", " ") for line in lines)


def facts_file(places: list, facts: dict) -> bytes | None:
    """f/<pack>.bin: where each place's text is and how long, then the texts. None if no
    place in the pack has any."""
    texts = [fact_text(facts[key]).encode("utf-8") if key in facts else b"" for key in places]
    if not any(texts):
        return None
    at = HEADER.size + len(texts) * FACT_REC.size
    rows = []
    for text in texts:
        rows.append(FACT_REC.pack(at, len(text)))
        at += len(text)
    return HEADER.pack(b"FHFC", FORMAT_VERSION, FACT_REC.size, len(rows)) + b"".join(rows) + b"".join(texts)


def load_json(path: Path, problems: Problems):
    if not problems.check(path.is_file(), f"missing file {path}"):
        return None
    return json.loads(path.read_text(encoding="utf-8"))


def run_app_logic(app: Path) -> dict:
    result = subprocess.run(
        ["node", "--experimental-transform-types", "--disable-warning=ExperimentalWarning",
         str(HERE / "app_logic.mjs"), str(app)],
        capture_output=True, text=True, encoding="utf-8",
    )
    if result.returncode != 0:
        sys.exit(f"app_logic.mjs failed:\n{result.stderr}")
    return json.loads(result.stdout)


def git_commit(repo: Path) -> str:
    result = subprocess.run(["git", "-C", str(repo), "log", "-1", "--format=%h", "--", "flaggapp"],
                            capture_output=True, text=True)
    return result.stdout.strip() or "unknown"


def map_point(lon, lat) -> bytes:
    """A point of an outline, in hundredths of a degree."""
    return struct.pack("<hh", js_round(lon * 100), js_round(lat * 100))


def map_polygon(polygon) -> bytes:
    """A polygon: its rings (outline first, then holes), each a flat [lon, lat, ...] list."""
    out = bytearray(struct.pack("<H", len(polygon)))
    for ring in polygon:
        out += struct.pack("<H", len(ring) // 2)
        for i in range(0, len(ring) - 1, 2):
            out += map_point(ring[i], ring[i + 1])
    return bytes(out)


def pack_map(pack) -> bytes:
    """One pack's outlines for Find on Map: the camera, then each place in pack order."""
    (lat, lon), (lat_span, lon_span) = pack["camera"]["center"], pack["camera"]["span"]
    out = bytearray(struct.pack("<hhHH", *(js_round(v * 100) for v in (lat, lon, lat_span, lon_span))))
    for region in pack["regions"]:
        polygons = region.get("polygons") or []
        label = region.get("label")
        # The app gives a dot to places marked as such, or that have no outline.
        marker = bool(region.get("marker")) or not polygons
        out += struct.pack("<B", (1 if marker else 0) | (2 if label else 0))
        out += map_point(label[1], label[0]) if label else map_point(0, 0)
        out += struct.pack("<H", len(polygons))
        for polygon in polygons:
            out += map_polygon(polygon)
    return HEADER.pack(b"FHMP", FORMAT_VERSION, 0, len(pack["regions"])) + bytes(out)


def base_map(polygons) -> bytes:
    """The world's land, drawn faintly behind a pack. Each polygon carries its bounds and
    length, so the ones off screen can be skipped without reading them."""
    out = bytearray(HEADER.pack(b"FHBM", FORMAT_VERSION, 0, len(polygons)))
    for polygon in polygons:
        outline = polygon[0]
        xs, ys = outline[0::2], outline[1::2]
        body = map_polygon(polygon)
        out += struct.pack("<I", len(body)) + map_point(min(xs), min(ys)) + map_point(max(xs), max(ys)) + body
    return bytes(out)


def export(app: Path, out: Path) -> dict:
    started = time.time()
    problems = Problems()
    packs_dir = app / "assets" / "packs"
    flags_dir = app / "assets" / "flags"

    catalog = load_json(packs_dir / "catalog.json", problems)
    directory = load_json(packs_dir / "flag-directory.json", problems)
    tones = load_json(packs_dir / "flag-tones.json", problems)
    shapes = load_json(packs_dir / "flag-shapes.json", problems)
    colours = load_json(packs_dir / "flag-colours.json", problems)
    cutouts = load_json(packs_dir / "flag-cutouts.json", problems)
    niche = load_json(packs_dir / "niche.json", problems)
    daily = load_json(packs_dir / "flag-of-the-day.json", problems)
    if problems:
        fail(problems)
    cutouts = set(cutouts)

    # Packs, in catalog order. "Coming soon" packs are left out, as in the app.
    sections = [(s, [e for e in s["packs"] if e.get("available")]) for s in catalog["sections"]]
    entries = [(s, e) for s, es in sections for e in es]
    packs, region_names = [], {}
    for _, entry in entries:
        pack = load_json(packs_dir / f"{entry['id']}.json", problems)
        if pack is None:
            continue
        problems.check(pack.get("title"), f"{entry['id']}: pack has no title")
        problems.check(len(pack["regions"]) == entry.get("regionCount"),
                       f"{entry['id']}: {len(pack['regions'])} regions, catalog says {entry.get('regionCount')}")
        seen = set()
        for region in pack["regions"]:
            where = f"{entry['id']}/{region.get('id')}"
            problems.check(region.get("id") and region["id"] not in seen, f"{where}: missing or repeated id")
            seen.add(region.get("id"))
            problems.check((region.get("name") or "").strip(), f"{where}: no name")
            flag = region["flag"]
            # {} means the place has no flag. A remote-only flag would be an image we don't have.
            if flag:
                if problems.check("asset" in flag, f"{where}: flag has no bundled image ({flag})"):
                    region_names.setdefault(flag["asset"], region.get("name"))
        packs.append(pack)

    # Every image any screen can ask for.
    assets = [f["a"] for f in directory["flags"]]
    problems.check(len(set(assets)) == len(assets), "flag-directory.json repeats an image")
    for f in directory["flags"]:
        problems.check((f.get("n") or "").strip(), f"directory: no name for {f['a']}")
    extra = set(region_names) - set(assets)
    extra |= {e["countryFlag"] for _, e in entries if e.get("countryFlag")} - set(assets)
    assets += sorted(extra)
    index = {asset: i for i, asset in enumerate(assets)}
    for asset in assets:
        problems.check((flags_dir / f"{asset}.png").is_file(), f"missing image assets/flags/{asset}.png")
        for table, name in ((tones, "flag-tones"), (shapes, "flag-shapes"), (colours, "flag-colours")):
            problems.check(asset in table, f"{asset}: not in {name}.json")
    if problems:
        fail(problems)

    logic = run_app_logic(app)

    pack_index = {pack["id"]: i for i, pack in enumerate(packs)}
    region_index = {(p["id"], r["id"]): i for p in packs for i, r in enumerate(p["regions"])}
    directory_by_asset = {f["a"]: f for f in directory["flags"]}
    containing = {}
    for pack_id, members in directory["packs"].items():
        problems.check(pack_id in pack_index, f"directory lists unknown pack {pack_id}")
        for asset in members:
            containing.setdefault(asset, []).append(pack_index.get(pack_id))
    homes = {}
    for places in directory.get("homes", {}).values():
        keys = []
        for pack_id, region_id in places:
            problems.check((pack_id, region_id) in region_index, f"homes: no region {pack_id}/{region_id}")
            keys.append(f"{pack_id}/{region_id}")
        for key in keys:
            homes[key] = [k for k in keys if k != key]
    for entry in daily:
        problems.check((entry["packID"], entry["regionID"]) in region_index and entry["asset"] in index,
                       f"flag of the day {entry.get('name')}: {entry['packID']}/{entry['regionID']} not found")
    if problems:
        fail(problems)

    staging = out.with_name(out.name + ".new")
    if staging.exists():
        shutil.rmtree(staging)
    (staging / "p").mkdir(parents=True)
    (staging / "m").mkdir()
    (staging / "f").mkdir()
    facts = json.loads(FACTS.read_text(encoding="utf-8")) if FACTS.is_file() else {}

    def write(name, data):
        (staging / name).write_bytes(data)

    def table(magic, record, rows, tail=b""):
        return HEADER.pack(magic, FORMAT_VERSION, record.size, len(rows)) + b"".join(rows) + tail

    # Images: one file per size, so the SD card holds 4 big files rather than 14,000 small ones.
    image_files = {code: (staging / f"img_{code}.bin").open("wb") for code, _, _ in SIZES}
    flag_strings = Strings()
    flag_rows = []
    cursor = {code: 0 for code, _, _ in SIZES}
    big_rows, big_data = [], bytearray()
    big_start = HEADER.size + len(assets) * BIG_REC.size
    for i, asset in enumerate(assets):
        path = flags_dir / f"{asset}.png"
        try:
            with Image.open(path) as source:
                image = source.convert("RGBA")
        except OSError as error:
            sys.exit(f"can't read {path}: {error}")
        shaped = asset in cutouts
        offsets, dims = [], []
        for code, box_w, box_h in SIZES:
            w, h = fit(image.width, image.height, box_w, box_h)
            data = pixels565(image.resize((w, h), Image.LANCZOS), shaped)
            image_files[code].write(data)
            offsets.append(cursor[code])
            dims += [w, h]
            cursor[code] += len(data)

        w, h = fit(image.width, image.height, *BIG)
        packed = pack_runs(pixels565_fast(image.resize((w, h), Image.LANCZOS), shaped))
        big_rows.append(BIG_REC.pack(big_start + len(big_data), len(packed), w, h))
        big_data += packed

        entry = directory_by_asset.get(asset)
        name = entry["n"] if entry else region_names.get(asset) or asset.split("/")[-1]
        tone = tones[asset]
        tinct = logic["tinctures"][asset]
        looks = logic["lookalikes"][i] if entry else []
        flag_rows.append(FLAG_REC.pack(
            flag_strings.add(name),
            flag_strings.add(logic["ratios"][asset]),
            flag_strings.add(",".join(str(p) for p in containing.get(asset, []))),
            *offsets, *dims,
            rgb565(*bytes.fromhex(tone[:6])),
            (1 if tone[6] == "i" else 0) | (2 if shaped else 0) | (4 if entry else 0),
            len(tinct), *(tinct + [0] * (9 - len(tinct))),
            tenths(entry["s"]) if entry else NONE16,
            entry["k"] if entry else 0,
            pack_index[entry["p"]] if entry else NONE16,
            region_index[(entry["p"], entry["r"])] if entry else NONE16,
            *(looks + [NONE16] * (4 - len(looks))),
        ))
        if (i + 1) % 500 == 0:
            print(f"  {i + 1}/{len(assets)} flags", flush=True)
    for handle in image_files.values():
        handle.close()
    write("big.bin", table(b"FHBG", BIG_REC, big_rows, bytes(big_data)))
    write("flags.bin", table(b"FHFL", FLAG_REC, flag_rows))
    write("flags.str", bytes(flag_strings.data))

    # Packs, and one file of regions per pack that is loaded whole when the pack is open.
    pack_strings = Strings()
    pack_rows = []
    section_of = {e["id"]: s for s, e in entries}
    largest_pack = 0
    quizzable_total = flagless = 0
    for number, pack in enumerate(packs):
        section, entry = section_of[pack["id"]], entries[number][1]
        info = logic["packs"][pack["id"]]
        strings = Strings()
        rows = []
        for region in pack["regions"]:
            asset = region["flag"].get("asset")
            excluded = bool(region.get("excludeFromQuiz"))
            quizzable = bool(asset) and not excluded
            marker = bool(region.get("marker")) or not region.get("polygons")
            quizzable_total += quizzable
            flagless += not asset
            rank = region.get("nicheRank") or 0
            rows.append(REGION_REC.pack(
                strings.add(region["id"]),
                strings.add(region["name"]),
                strings.add(region.get("localName")),
                strings.add("\n".join(region.get("aliases") or [])),
                strings.add(region.get("note")),
                strings.add("\n".join(homes.get(f"{pack['id']}/{region['id']}", []))),
                index[asset] if asset else NONE16,
                tenths(region.get("niche")),
                rank,
                region.get("difficulty", 1),
                (1 if marker else 0) | (2 if excluded else 0) | (4 if quizzable else 0),
            ))
        orders = b"".join(struct.pack(f"<{len(rows)}H", *info[k]) for k in ("byName", "byNiche"))
        data = table(b"FHRG", REGION_REC, rows, orders + bytes(strings.data))
        largest_pack = max(largest_pack, len(data))
        write(f"p/{number}.bin", data)
        if pack.get("hasMap") is not False:
            write(f"m/{number}.bin", pack_map(pack))
        told = facts_file([f"{pack['id']}/{r['id']}" for r in pack["regions"]], facts)
        if told:
            write(f"f/{number}.bin", told)

        place = info["place"]
        country_flag = entry.get("countryFlag")
        pack_rows.append(PACK_REC.pack(
            *(pack_strings.add(text) for text in (
                pack["id"], pack["title"], pack.get("subtitle"), section["id"], place["country"],
                place["kind"], place["tag"], pack.get("flagNote"), pack.get("disputedNote"),
                "\n".join(pack.get("ignoredWords") or []))),
            tenths(entry.get("niche")),
            len(rows),
            index[country_flag] if country_flag else NONE16,
            pack.get("level") or 1,
            logic["packTier"][pack["id"]],
            0 if pack.get("hasMap") is False else 1,
        ))
    basemap = load_json(packs_dir / "basemap.json", problems)
    if problems:
        fail(problems)
    write("m/base.bin", base_map(basemap["polygons"]))
    # Which collectable flags each pack has, for Today's "From your niches".
    write("packflags.tsv", "".join(
        f"{i}\t{','.join(str(index[a]) for a in directory['packs'].get(p['id'], []) if a in index)}\n"
        for i, p in enumerate(packs)).encode("utf-8"))
    write("packs.bin", table(b"FHPK", PACK_REC, pack_rows))
    write("packs.str", bytes(pack_strings.data))

    # Small tables.
    write("cats.tsv", "".join(
        "\t".join([c["id"], c["title"], ",".join(str(index[a]) for a in c["flags"]),
                   ",".join(str(pack_index[p]) for p in c["packs"])]) + "\n"
        for c in logic["categories"]).encode("utf-8"))
    write("tinct.tsv", "".join(f"{t['name']}\t{t['swatch']}\n" for t in logic["tinctureTable"]).encode("utf-8"))
    write("search.tsv", "".join(f"{text}\t{i}\n" for i, text in enumerate(logic["search"])).encode("utf-8"))
    daily_record = struct.Struct("<3H")
    write("daily.bin", table(b"FHDY", daily_record, [
        daily_record.pack(index[d["asset"]], pack_index[d["packID"]], region_index[(d["packID"], d["regionID"])])
        for d in logic["dailyOrder"]]))
    pool_record = struct.Struct("<HH")
    write("pool.bin", table(b"FHPL", pool_record, [
        pool_record.pack(i, tenths(directory["flags"][i]["s"])) for i in logic["pool"]]))

    files = sorted(p for p in staging.rglob("*") if p.is_file())
    manifest = [
        f"version={FORMAT_VERSION}",
        f"source={git_commit(app.parent)}",
        f"packs={len(packs)}",
        f"flags={len(assets)}",
        f"directory={len(directory['flags'])}",
        f"ranked={niche['total']}",
        f"daily={len(logic['dailyOrder'])}",
        *(f"size.{code}={w}x{h}" for code, w, h in SIZES),
        *(f"file.{p.relative_to(staging).as_posix()}={p.stat().st_size},{zlib.crc32(p.read_bytes()):08x}"
          for p in files),
    ]
    write("manifest.txt", ("\n".join(manifest) + "\n").encode("utf-8"))

    if out.exists():
        shutil.rmtree(out)
    staging.rename(out)

    files = [p for p in out.rglob("*") if p.is_file()]
    report = {
        "source commit": git_commit(app.parent),
        "packs": len(packs),
        "coming-soon packs left out": sum(len(s["packs"]) for s in catalog["sections"]) - len(packs),
        "learn categories": len(logic["categories"]),
        "places (regions)": len(region_index),
        "places with a flag": len(region_index) - flagless,
        "places with no flag": flagless,
        "places a quiz can ask": quizzable_total,
        "flag images": len(assets),
        "collectable flags (directory)": len(directory["flags"]),
        "ranked flags": niche["total"],
        "shaped (non-rectangular) flags": len(cutouts & set(assets)),
        "flags shared between places": len(directory.get("homes", {})),
        "flag of the day cycle": len(logic["dailyOrder"]),
        "daily challenge pool": len(logic["pool"]),
        "largest pack file (bytes)": largest_pack,
        "files": len(files),
        "bytes": sum(p.stat().st_size for p in files),
        "bytes on card (32 KB clusters)": sum(math.ceil(p.stat().st_size / CLUSTER) * CLUSTER for p in files),
        "seconds": round(time.time() - started, 1),
    }
    for code, _, _ in SIZES:
        report[f"img_{code}.bin bytes"] = (out / f"img_{code}.bin").stat().st_size
    return report


def fail(problems):
    print(f"EXPORT FAILED: {len(problems)} problem(s)", file=sys.stderr)
    for problem in problems:
        print(f"  - {problem}", file=sys.stderr)
    sys.exit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--app", type=Path, default=app_repo() / "flaggapp")
    parser.add_argument("--out", type=Path, default=ROOT / "sd" / "fh")
    args = parser.parse_args()
    report = export(args.app.resolve(), args.out.resolve())
    width = max(map(len, report))
    for key, value in report.items():
        print(f"{key:<{width}}  {value:,}" if isinstance(value, int) else f"{key:<{width}}  {value}")
    (args.out.resolve().parent / "report.json").write_text(json.dumps(report, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

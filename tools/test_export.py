"""Checks the SD card folder against the app's data. Run export.py first.

    python tools/test_export.py
"""
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

import export
from app_repo import ROOT, require_app

REPO = require_app()
APP = REPO / "flaggapp"
PACKS = APP / "assets" / "packs"
SD = ROOT / "sd" / "fh"


def read_json(name):
    return json.loads((PACKS / name).read_text(encoding="utf-8"))


def string(table: bytes, offset: int) -> str:
    return table[offset : table.index(b"\0", offset)].decode("utf-8")


def table(name, magic, record):
    data = (SD / name).read_bytes()
    found, version, size, count = export.HEADER.unpack_from(data)
    assert (found, version, size) == (magic, export.FORMAT_VERSION, record.size), name
    start = export.HEADER.size
    rows = [record.unpack_from(data, start + i * size) for i in range(count)]
    return rows, data[start + count * size :]


class SdFolder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_json("catalog.json")
        cls.entries = [e for s in cls.catalog["sections"] for e in s["packs"] if e["available"]]
        cls.flags, _ = table("flags.bin", b"FHFL", export.FLAG_REC)
        cls.strings = (SD / "flags.str").read_bytes()
        cls.packs, _ = table("packs.bin", b"FHPK", export.PACK_REC)
        cls.pack_strings = (SD / "packs.str").read_bytes()
        manifest = (SD / "manifest.txt").read_text(encoding="utf-8").splitlines()
        cls.manifest = dict(line.split("=", 1) for line in manifest)

    def test_manifest_matches_files(self):
        listed = {k[5:]: v for k, v in self.manifest.items() if k.startswith("file.")}
        on_disk = {p.relative_to(SD).as_posix() for p in SD.rglob("*") if p.is_file()} - {"manifest.txt"}
        self.assertEqual(set(listed), on_disk)
        for name, value in listed.items():
            data = (SD / name).read_bytes()
            self.assertEqual(value, f"{len(data)},{zlib.crc32(data):08x}", name)

    def test_every_image_is_where_its_record_says(self):
        for column, (code, box_w, box_h) in enumerate(export.SIZES):
            expected = 0
            for row in self.flags:
                offset, w, h = row[3 + column], row[7 + column * 2], row[8 + column * 2]
                self.assertEqual(offset, expected)
                self.assertTrue(0 < w <= box_w and 0 < h <= box_h)
                expected += w * h * 2
            self.assertEqual((SD / f"img_{code}.bin").stat().st_size, expected)

    def test_every_fact_reaches_its_place(self):
        facts = json.loads(export.FACTS.read_text(encoding="utf-8"))
        told = 0
        for number, entry in enumerate(self.entries):
            keys = [f"{entry['id']}/{r['id']}" for r in read_json(f"{entry['id']}.json")["regions"]]
            path = SD / "f" / f"{number}.bin"
            if not any(key in facts for key in keys):
                self.assertFalse(path.exists(), path)
                continue
            data = path.read_bytes()
            magic, _, size, count = export.HEADER.unpack_from(data)
            self.assertEqual((magic, size, count), (b"FHFC", export.FACT_REC.size, len(keys)))
            for i, key in enumerate(keys):
                at, length = export.FACT_REC.unpack_from(data, export.HEADER.size + i * size)
                expected = export.fact_text(facts[key]) if key in facts else ""
                self.assertEqual(data[at : at + length].decode("utf-8"), expected, key)
                self.assertLessEqual(length, 4096, key)  # more than the device reads
                told += key in facts
        self.assertEqual(told, len(facts))

    def test_every_place_matches_its_pack(self):
        self.assertEqual([string(self.pack_strings, p[0]) for p in self.packs], [e["id"] for e in self.entries])
        for number, entry in enumerate(self.entries):
            source = read_json(f"{entry['id']}.json")
            rows, tail = table(f"p/{number}.bin", b"FHRG", export.REGION_REC)
            count = len(rows)
            by_name = struct.unpack_from(f"<{count}H", tail)
            by_niche = struct.unpack_from(f"<{count}H", tail, count * 2)
            self.assertEqual(sorted(by_name), list(range(count)))
            self.assertEqual(sorted(by_niche), list(range(count)))
            strings = tail[count * 4 :]
            self.assertEqual(count, len(source["regions"]))
            for row, region in zip(rows, source["regions"]):
                self.assertEqual(string(strings, row[0]), region["id"])
                self.assertEqual(string(strings, row[1]), region["name"])
                self.assertEqual(string(strings, row[2]), region.get("localName") or "")
                self.assertEqual(string(strings, row[3]), "\n".join(region.get("aliases") or []))
                flag, niche, rank = row[6], row[7], row[8]
                asset = region["flag"].get("asset")
                if asset:
                    name = string(self.strings, self.flags[flag][0])
                    self.assertTrue(name, asset)
                else:
                    self.assertEqual(flag, export.NONE16)
                self.assertEqual(niche, export.tenths(region.get("niche")))
                self.assertEqual(rank, region.get("nicheRank") or 0)

    def test_directory_records(self):
        directory = read_json("flag-directory.json")
        tones = read_json("flag-tones.json")
        for i, source in enumerate(directory["flags"]):
            row = self.flags[i]
            self.assertEqual(string(self.strings, row[0]), source["n"])
            self.assertEqual(row[15], export.rgb565(*bytes.fromhex(tones[source["a"]][:6])))
            score, rank, looks = row[27], row[28], row[31:35]
            self.assertEqual((score, rank), (export.tenths(source["s"]), source["k"]))
            self.assertNotIn(i, looks)

    def test_flag_of_the_day_matches_widget_data(self):
        """Runs the real tools/widget_data.mjs, in a copy so nothing in flaggapp changes."""
        with tempfile.TemporaryDirectory() as temp:
            copy = Path(temp)
            shutil.copytree(REPO / "tools", copy / "tools", ignore=shutil.ignore_patterns("flags", "node_modules"))
            shutil.copytree(APP / "src" / "lib", copy / "flaggapp" / "src" / "lib")
            shutil.copytree(APP / "assets", copy / "flaggapp" / "assets")
            subprocess.run(["node", str(copy / "tools" / "widget_data.mjs")], check=True, capture_output=True)
            widget = json.loads((copy / "flaggapp" / "targets" / "widget" / "assets" / "flags.json")
                                .read_text(encoding="utf-8"))["flags"]
        days, _ = table("daily.bin", b"FHDY", struct.Struct("<3H"))
        self.assertEqual(len(days), len(widget))
        for day, (row, expected) in enumerate(zip(days, widget)):
            flag, pack, region = row
            rows, tail = table(f"p/{pack}.bin", b"FHRG", export.REGION_REC)
            strings = tail[len(rows) * 4 :]
            self.assertEqual(string(strings, rows[region][0]), expected["regionID"], f"day {day}")
            self.assertEqual(string(self.pack_strings, self.packs[pack][0]), expected["packID"], f"day {day}")
            self.assertEqual(rows[region][6], flag, f"day {day}")


class Failures(unittest.TestCase):
    """A broken copy of the app must stop the export and leave earlier output alone."""

    def run_broken(self, breaker):
        with tempfile.TemporaryDirectory() as temp:
            app = Path(temp) / "flaggapp"
            shutil.copytree(APP / "assets", app / "assets")
            breaker(app / "assets")
            out = Path(temp) / "out" / "fh"
            out.mkdir(parents=True)
            (out / "keep").write_text("old")
            result = subprocess.run(
                [sys.executable, str(export.HERE / "export.py"), "--app", str(app), "--out", str(out)],
                capture_output=True, text=True, encoding="utf-8")
            self.assertEqual(result.returncode, 1, result.stdout)
            self.assertEqual((out / "keep").read_text(), "old")
            return result.stderr

    def test_missing_image(self):
        error = self.run_broken(lambda assets: (assets / "flags" / "Countries" / "Japan.png").unlink())
        self.assertIn("Countries/Japan.png", error)

    def test_missing_name(self):
        def blank(assets):
            path = assets / "packs" / "us-states.json"
            pack = json.loads(path.read_text(encoding="utf-8"))
            pack["regions"][0]["name"] = ""
            path.write_text(json.dumps(pack), encoding="utf-8")

        self.assertIn("us-states/US-AL: no name", self.run_broken(blank))


def contact_sheet(path, names):
    """Decodes some images from the SD files back to a PNG, to check them by eye."""
    from PIL import Image

    flags, _ = table("flags.bin", b"FHFL", export.FLAG_REC)
    strings = (SD / "flags.str").read_bytes()
    wanted = {string(strings, row[0]): row for row in flags}
    sheet = Image.new("RGB", (len(names) * 112, 162), (246, 245, 244))
    for x, name in enumerate(names):
        row = wanted[name]
        y = 2
        for column, (code, _, _) in enumerate(export.SIZES):
            offset, w, h = row[3 + column], row[7 + column * 2], row[8 + column * 2]
            with open(SD / f"img_{code}.bin", "rb") as handle:
                handle.seek(offset)
                data = handle.read(w * h * 2)
            for i in range(w * h):
                value = int.from_bytes(data[i * 2 : i * 2 + 2], "big")
                if value != export.KEY:
                    rgb = ((value >> 11) << 3, ((value >> 5) & 63) << 2, (value & 31) << 3)
                    sheet.putpixel((x * 112 + 4 + i % w, y + i // w), rgb)
            y += h + 3
    sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(path)


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "--sheet":
        contact_sheet(sys.argv[2], ["Japan", "El Salvador", "Nepal", "Ohio", "Wales", "Brittany", "Mauritius"])
    else:
        unittest.main()

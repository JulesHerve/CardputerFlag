#!/usr/bin/env python3
"""Talks to Flag Hunter Mini on a connected Cardputer (src/main.cpp).

    python tools/device.py --port COM3 ping
    python tools/device.py --port COM3 card            copy sd/fh onto the card in the device
    python tools/device.py --port COM3 time            set its clock from this computer
    python tools/device.py --port COM3 keys 2 ok ok    press keys (ok back tab del space, or a character)
    python tools/device.py --port COM3 shot out.png    save what is on the screen
    python tools/device.py --port COM3 bench [n]       time how long flag pages take to open

Needs pyserial. Copying the whole card over USB takes a while; putting
the card in a reader and copying the folder is much quicker.
"""
import argparse
import struct
import sys
import time
import zlib
from pathlib import Path

import serial

ROOT = Path(__file__).resolve().parent.parent


class Device:
    def __init__(self, port: str):
        self.port = serial.Serial()
        self.port.port = port
        self.port.baudrate = 115200
        self.port.timeout = 1
        self.port.write_timeout = 10
        # Both low, so that opening the port doesn't restart the board.
        self.port.dtr = False
        self.port.rts = False
        self.port.open()
        self.port.dtr = True
        self.port.reset_input_buffer()

    def send(self, line: str):
        self.port.write((line + "\n").encode())

    def expect(self, *starts: str, timeout: float = 10, show: bool = False, required: bool = True) -> str:
        """The next reply that begins with one of `starts`; "" if none and not `required`."""
        end = time.time() + timeout
        seen = []
        while time.time() < end:
            line = self.port.readline().decode("utf-8", "replace").strip()
            if not line:
                continue
            if line.startswith("ERR"):
                sys.exit(f"The device says: {line}")
            # The board's own log lines can run into a reply, so look inside the line.
            found = [at for at in (line.find(s) for s in starts) if at >= 0]
            if found:
                return line[min(found):]
            seen = (seen + [line])[-3:]
            if show:
                print(line)
        if not required:
            return ""
        sys.exit(f"No answer from the device (waiting for {' or '.join(starts)}); last heard: {seen}")

    def size(self, path: str) -> int:
        # A short reply now and then never arrives over the board's USB, so ask again.
        for attempt in range(4):
            self.port.reset_input_buffer()
            self.send(f"size {path}")
            line = self.expect("SIZE", timeout=3, required=False)
            if line:
                if attempt:
                    time.sleep(0.3)  # let a late first reply arrive, so the next question drops it
                return int(line.split()[1])
        sys.exit(f"The device stopped answering (asking the size of {path})")

    def checksum(self, path: str):
        """The length and CRC32 of a file on the card; length -1 if it isn't there."""
        self.port.reset_input_buffer()
        self.send(f"crc {path}")
        _, length, crc = self.expect("CRC", timeout=600).split()[:3]
        return int(length), int(crc, 16)

    def put(self, path: str, data: bytes, start: int = 0):
        """Writes a file, or with `start` the rest of one that has that much already."""
        data = data[start:]
        self.send(f"{'add' if start else 'put'} {path} {len(data)}")
        self.expect("GO")
        for at in range(0, len(data), 4096):
            self.port.write(data[at:at + 4096])
            end = time.time() + 15
            while True:
                got = self.port.read(1)
                if got == b".":
                    break
                if got == b"E":
                    sys.exit("The device says: E" + self.port.readline().decode(errors="replace").strip())
                if time.time() > end:
                    sys.exit(f"The device stopped answering while writing {path}")
        reply = self.expect("OK", timeout=30)
        if int(reply.split()[1], 16) != zlib.crc32(data):
            sys.exit(f"{path} was damaged on the way: run again")


def send_file(device: Device, name: str, data: bytes):
    """Puts one file, carrying on from where it stopped if the link stalls."""
    big = len(data) > 1 << 20
    for attempt in range(30):
        start = 0
        if big:
            have, crc = device.checksum(name)
            if have == len(data) and crc == zlib.crc32(data):
                return
            if 0 < have < len(data) and crc == zlib.crc32(data[:have]):
                start = have
                print(f"\n{name}: carrying on from {have / 1e6:.1f} MB", flush=True)
        try:
            device.put(name, data, start)
            return
        except SystemExit as error:
            print(f"\n{error} (try {attempt + 1})", flush=True)
            time.sleep(7)  # the device gives up on the piece it was waiting for after 5 s
            device.port.reset_input_buffer()
    sys.exit(f"Couldn't copy {name}")


def copy_card(device: Device, everything: bool):
    folder = ROOT / "sd" / "fh"
    if not (folder / "manifest.txt").is_file():
        sys.exit("sd/fh is missing: run tools/export.py first")
    # The manifest goes last, so a half-copied card is never taken for a whole one.
    files = sorted((p for p in folder.rglob("*") if p.is_file()), key=lambda p: (p.name == "manifest.txt", str(p)))
    total = sum(p.stat().st_size for p in files)
    done, started = 0, time.time()
    for path in files:
        name = path.relative_to(folder).as_posix()
        data = path.read_bytes()
        if everything or name == "manifest.txt" or device.size(name) != len(data):
            send_file(device, name, data)
        done += len(data)
        rate = done / max(time.time() - started, 0.1)
        print(f"\r{done / 1e6:6.1f} of {total / 1e6:.1f} MB  {rate / 1e3:5.0f} KB/s  {name:<20}", end="", flush=True)
    print()
    device.send("restart")
    device.expect("OK")


def write_png(out: Path, width: int, height: int, rows: list):
    def chunk(kind: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit RGB
    pixels = zlib.compress(b"".join(b"\0" + row for row in rows))
    out.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b""))


def screenshot(device: Device, out: Path):
    want = 320 * 240 * 2
    # The board's USB drops a few bytes now and then, so ask again for a short picture.
    for attempt in range(4):
        time.sleep(0.3)
        device.port.reset_input_buffer()
        device.send("shot")
        device.expect("SHOT")
        data, last = b"", time.time()
        while len(data) < want and time.time() - last < 2:
            got = device.port.read(min(want - len(data), device.port.in_waiting or 1))
            if got:
                data, last = data + got, time.time()
        if len(data) == want:
            break
        print(f"got {len(data)} of {want} bytes, asking again")
    else:
        sys.exit("The picture was cut short")
    rows = []
    for y in range(240):
        row = b""
        for x in range(320):
            i = (y * 320 + x) * 2
            c = data[i] | (data[i + 1] << 8)
            row += bytes(((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)) * 2
        rows += [row] * 2  # twice the size, to read easily
    write_png(out, 640, 480, rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", default="COM3")
    parser.add_argument("command", choices=["ping", "card", "time", "keys", "shot", "bench", "restart"])
    parser.add_argument("args", nargs="*")
    parser.add_argument("--all", action="store_true", help="card: rewrite files that are already there")
    args = parser.parse_args()
    device = Device(args.port)

    if args.command == "ping":
        device.send("ping")
        print(device.expect("FH "))
    elif args.command == "card":
        copy_card(device, args.all)
    elif args.command == "time":
        device.send(f"time {int(time.time())}")
        device.expect("OK")
    elif args.command == "keys":
        for key in args.args:
            device.send(f"key {key}")
            device.expect("OK")
    elif args.command == "shot":
        screenshot(device, Path(args.args[0] if args.args else "shot.png"))
    elif args.command == "bench":
        device.send(f"bench {args.args[0] if args.args else 0}")
        print(device.expect("BENCH", timeout=1800, show=True))
    elif args.command == "restart":
        device.send("restart")
        device.expect("OK")


if __name__ == "__main__":
    main()

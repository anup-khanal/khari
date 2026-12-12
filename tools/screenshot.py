#!/usr/bin/env python3
"""Saves screenshots of the board's screen as PNG, over the USB serial port.

    python3 tools/screenshot.py /dev/cu.usbserial-XXXX out.png          # current page
    python3 tools/screenshot.py /dev/cu.usbserial-XXXX shots/ --pages 4  # one per page

Needs pyserial. Opening the port restarts the board, so this waits for it to
reconnect to the Mac and load its icons first (--wait seconds). Each
screenshot takes about 70 s to transfer at 115200 baud.
"""
import argparse
import os
import struct
import time
import zlib

import serial


def png(path, w, h, rgb565):
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            v = rgb565[(y * w + x) * 2] | rgb565[(y * w + x) * 2 + 1] << 8
            r, g, b = v >> 11 & 31, v >> 5 & 63, v & 31
            rows += bytes((r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(rows), 9)))
        f.write(chunk(b"IEND", b""))


def shoot(port):
    port.reset_input_buffer()
    port.write(b"S")
    deadline = time.time() + 10
    line = b""
    while not line.startswith(b"SHOT "):
        if time.time() > deadline:
            raise SystemExit("no screenshot from the board (is the firmware current?)")
        line = port.readline().strip()
    w, h = map(int, line[5:].split(b"x"))
    # 768 KB at 115200 baud takes about 70 s.
    port.timeout = w * h * 2 * 10 / port.baudrate + 20
    data = port.read(w * h * 2)
    port.timeout = 5
    if len(data) != w * h * 2:
        raise SystemExit(f"short read: {len(data)} of {w * h * 2} bytes")
    return w, h, data


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port")
    ap.add_argument("out", help="PNG file, or a folder with --pages")
    ap.add_argument("--pages", type=int, default=0, help="capture this many pages, swiping between them")
    ap.add_argument("--wait", type=float, default=25, help="seconds to wait after the board restarts")
    args = ap.parse_args()

    port = serial.Serial(args.port, 115200, timeout=5)
    # Clean restart: pulse reset (RTS) with the boot pin (DTR) released, so the
    # board doesn't stay in reset or start in download mode.
    port.dtr = False
    port.rts = True
    time.sleep(0.1)
    port.rts = False
    print(f"waiting {args.wait:.0f} s for the board to start and connect...")
    time.sleep(args.wait)
    if args.pages:
        os.makedirs(args.out, exist_ok=True)
        for i in range(args.pages):
            path = os.path.join(args.out, f"page{i + 1}.png")
            png(path, *shoot(port))
            print("saved", path)
            port.write(b"P")
            time.sleep(1.5)
    else:
        png(args.out, *shoot(port))
        print("saved", args.out)


if __name__ == "__main__":
    main()

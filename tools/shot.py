#!/usr/bin/env python3
"""Screenshots from the board: send console lines, then "shot", and save what Chomp is drawing.

  shot.py OUT.png [--cmd "T:command" ...] [--at T] [--wait S]

The board draws the frame again into a buffer (palette indices, 155 x 155) and sends it with
its palette over the serial console; this writes it 3x enlarged, as on the 466 px screen.
Opening the port resets the board, so --at says when (seconds after opening) to take the shot.
"""
import argparse
import base64
import struct
import sys
import time
import zlib

import serial

ap = argparse.ArgumentParser()
ap.add_argument("out")
ap.add_argument("--cmd", action="append", default=[])
ap.add_argument("--at", default="5", help="seconds, or several: 4,6,8")
ap.add_argument("--wait", type=float, default=3)
ap.add_argument("--log", action="store_true", help="print the board's log")
ap.add_argument("--sheet", action="store_true", help="several shots side by side in one image (2x)")
ap.add_argument("--port", default="/dev/ttyACM0")
ap.add_argument("--keep", action="store_true", help="do not restart the board on open (see serial_log.py)")
a = ap.parse_args()

shots = [float(x) for x in str(a.at).split(",")]
cmds = sorted([(float(c.split(":", 1)[0]), c.split(":", 1)[1]) for c in a.cmd] + [(t, "shot") for t in shots])
s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.1
s.dtr, s.rts = a.keep, False
s.open()
t0, buf, n = time.time(), b"", 0
end = max(t for t, _ in cmds) + a.wait
while time.time() - t0 < end:
    while cmds and time.time() - t0 >= cmds[0][0]:
        s.write((cmds.pop(0)[1] + "\n").encode())
    buf += s.read(65536)
lines = buf.decode(errors="replace").splitlines()
img, pal, img565 = b"", b"", b""
frames = []


def png(path, w, h, rgb):
    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


for l in lines:
    if l.startswith("SHOT565 END"):
        w, h = map(int, l.split()[2:4])
        sc = 2 if w <= 240 else 1
        px = [struct.unpack_from("<H", img565, i * 2)[0] for i in range(min(w * h, len(img565) // 2))]
        out = bytearray()
        for y in range(h * sc):
            ry = (y // sc) * w
            for x in range(w * sc):
                c = px[ry + (x // sc)] if (ry + (x // sc)) < len(px) else 0
                out += bytes(((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31))
        path = a.out if n == 0 else a.out.replace(".png", f"_{n}.png")
        png(path, w * sc, h * sc, bytes(out))
        print("wrote", path)
        n += 1
        img565 = b""
    elif "SHOT565 " in l and not l.startswith("SHOT565 END"):
        img565 += base64.b64decode(l[l.index("SHOT565 ") + 8:])
    elif l.startswith("SHOT END"):
        w, h = map(int, l.split()[2:4])
        p = [struct.unpack("<H", pal[i:i + 2])[0] for i in range(0, len(pal), 2)]
        rgb = [((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31) for c in p]
        if a.sheet:
            frames.append([[rgb[v] if v < len(rgb) else (255, 0, 255) for v in img[y * w:(y + 1) * w]] for y in range(h)])
            img, pal = b"", b""
            n += 1
            continue
        out = bytearray()
        for y in range(h * 3):
            row = img[(y // 3) * w:(y // 3 + 1) * w]
            for x in range(w * 3):
                out += bytes(rgb[row[x // 3]] if row[x // 3] < len(rgb) else (255, 0, 255))
        path = a.out if n == 0 else a.out.replace(".png", f"_{n}.png")
        png(path, w * 3, h * 3, bytes(out))
        print("wrote", path)
        n += 1
        img, pal = b"", b""
    elif "SHOT " in l and not l.startswith("SHOT END"):   # (a stray log fragment may come first)
        img += base64.b64decode(l[l.index("SHOT ") + 5:])
    elif 0 <= l.find("PAL ") <= 12:
        pal += base64.b64decode(l[l.index("PAL ") + 4:])
    elif a.log and not l.startswith(("REC ",)):
        print(l[:220])
if frames:
    w, h, gap = len(frames[0][0]), len(frames[0]), 4
    W = len(frames) * (2 * w + gap) - gap
    out = bytearray()
    for y in range(2 * h):
        for i, f in enumerate(frames):
            for x in range(2 * w):
                out += bytes(f[y // 2][x // 2])
            if i < len(frames) - 1:
                out += bytes((60, 60, 60)) * gap
    png(a.out, W, 2 * h, bytes(out))
    print("wrote", a.out, len(frames), "shots")
if not n:
    print("no shot received", file=sys.stderr)
    sys.exit(1)

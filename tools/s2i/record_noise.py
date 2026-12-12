#!/usr/bin/env python3
"""Record the board's own microphone (console `rec`) into resources/s2i/noise/<name>.npy, so
training can mix in the real noise floor, hum and room of the device.

    .venv-tools/bin/python -I tools/s2i/record_noise.py [--seconds 5] [--count 6] [--name quiet]

Keep quiet near the board while it records (Chomp must not be talking).
"""
import argparse
import base64
import os
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402


def record(s, ms):
    s.reset_input_buffer()
    s.write(f"rec {ms}\n".encode())
    raw, buf, end = bytearray(), b"", time.time() + ms / 1000 + 10
    while time.time() < end:
        buf += s.read(65536)
        while b"\n" in buf:
            ln, buf = buf.split(b"\n", 1)
            ln = ln.strip()
            if ln.startswith(b"REC END"):
                return np.frombuffer(bytes(raw), "<i2")
            if ln.startswith(b"REC "):
                raw += base64.b64decode(ln[4:])
    raise TimeoutError("no REC END from the board")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=5)
    ap.add_argument("--count", type=int, default=6)
    ap.add_argument("--name", default="quiet")
    ap.add_argument("--port", default="/dev/ttyACM0")
    a = ap.parse_args()
    out = C.DATA / "noise"
    out.mkdir(parents=True, exist_ok=True)
    s = C.open_board(a.port)
    parts = []
    for k in range(a.count):
        x = record(s, int(a.seconds * 1000))
        rms = np.sqrt(np.mean((x / 32768.0) ** 2))
        print(f"take {k + 1}: {len(x) / C.SR:.1f} s, rms {20 * np.log10(rms + 1e-12):.1f} dBFS, "
              f"peak {20 * np.log10(np.abs(x).max() / 32768 + 1e-12):.1f} dBFS", flush=True)
        parts.append(x)
    x = np.concatenate(parts).astype(np.float32) / 32768.0
    np.save(out / f"{a.name}.npy", x)
    print(f"saved {out / (a.name + '.npy')} ({len(x) / C.SR:.0f} s)")


if __name__ == "__main__":
    main()

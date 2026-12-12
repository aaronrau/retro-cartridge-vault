#!/usr/bin/env python3
"""Capture the board's USB-Serial-JTAG log for N seconds (optionally resetting it first).

  serial_log.py [seconds=20] [--reset | --keep] [--port /dev/ttyACM0] [--cmd "T:command" ...]

--cmd sends a console line T seconds after start, e.g. --cmd "3:level" --cmd "5:say hello".

--keep opens the port without restarting the board (DTR stays high, so the USB-Serial-JTAG
never sees its reset pattern, RTS high with DTR low): you see the pet as he is right now.

Reconnects automatically if the USB port drops during a reset.
"""
import argparse
import sys
import time

import serial

ap = argparse.ArgumentParser()
ap.add_argument("seconds", nargs="?", type=float, default=20)
ap.add_argument("--reset", action="store_true")
ap.add_argument("--keep", action="store_true", help="do not restart the board on open")
ap.add_argument("--port", default="/dev/ttyACM0")
ap.add_argument("--cmd", action="append", default=[])
a = ap.parse_args()


def open_port():
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = a.port, 115200, 0.2
    s.dtr = a.keep
    s.rts = False
    s.open()
    return s


s = open_port()
if a.reset:
    s.rts = True   # EN low
    time.sleep(0.1)
    s.rts = False  # release: normal boot (DTR low keeps GPIO0 high)
start = time.time()
end = start + a.seconds
pending = sorted((float(c.split(":", 1)[0]), c.split(":", 1)[1]) for c in a.cmd)
while time.time() < end:
    while pending and time.time() - start >= pending[0][0]:
        t, line = pending.pop(0)
        try:
            s.write((line + "\n").encode())
            sys.stdout.write(f"\n>>> {line}\n")
        except (serial.SerialException, OSError):
            pass
    try:
        data = s.read(4096)
        if data:
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()
    except (serial.SerialException, OSError):
        try:
            s.close()
        except Exception:
            pass
        time.sleep(0.5)
        try:
            s = open_port()
        except Exception:
            pass

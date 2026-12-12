#!/usr/bin/env python3
"""Parse an ESP32 partition table out of a full flash dump (read-only).

Usage: parse_partitions.py <full_flash.bin> [offset=0x8000]

Prints the partition table and, for every app partition, whether it holds a
valid ESP app image (magic 0xE9) and its project name / version / IDF version
from the esp_app_desc_t that follows the first segment header.
"""
import hashlib
import struct
import sys

TYPES = {0x00: "app", 0x01: "data"}
APP_SUBTYPES = {0x00: "factory", 0x20: "test"}
APP_SUBTYPES.update({0x10 + i: f"ota_{i}" for i in range(16)})
DATA_SUBTYPES = {
    0x00: "ota", 0x01: "phy", 0x02: "nvs", 0x03: "coredump", 0x04: "nvs_keys",
    0x05: "efuse", 0x06: "undefined", 0x80: "esphttpd", 0x81: "fat",
    0x82: "spiffs", 0x83: "littlefs",
}


def cstr(b: bytes) -> str:
    return b.split(b"\0", 1)[0].decode("utf-8", "replace")


def app_desc(img: bytes):
    """Return (project, version, idf_ver, date, time) or None."""
    if len(img) < 0x100 or img[0] != 0xE9:
        return None
    # image header (24 bytes) + first segment header (8 bytes) -> esp_app_desc_t
    off = 24 + 8
    magic = struct.unpack_from("<I", img, off)[0]
    if magic != 0xABCD5432:
        return ("<no app desc>", "", "", "", "")
    version = cstr(img[off + 16: off + 48])
    project = cstr(img[off + 48: off + 80])
    time_ = cstr(img[off + 80: off + 96])
    date = cstr(img[off + 96: off + 112])
    idf = cstr(img[off + 112: off + 144])
    return (project, version, idf, date, time_)


def main():
    path = sys.argv[1]
    pt_off = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x8000
    data = open(path, "rb").read()
    print(f"dump: {path}  size: {len(data)} bytes ({len(data) / 1048576:.1f} MiB)")
    print(f"sha256: {hashlib.sha256(data).hexdigest()}")
    bl = data[0:0x8000]
    print(f"bootloader @0x0: magic=0x{bl[0]:02X} ({'valid' if bl[0] == 0xE9 else 'INVALID'})")
    print(f"\npartition table @0x{pt_off:X}:")
    print(f"  {'name':<16}{'type':<6}{'subtype':<10}{'offset':>10}{'size':>10}  contents")
    for i in range(0, 0xC00, 32):
        e = data[pt_off + i: pt_off + i + 32]
        magic = struct.unpack_from("<H", e, 0)[0]
        if magic == 0xEBEB:
            print(f"  (md5 checksum entry)")
            continue
        if magic != 0x50AA:
            break
        ptype, sub, off, size = struct.unpack_from("<BBII", e, 2)
        name = cstr(e[12:28])
        tname = TYPES.get(ptype, f"0x{ptype:02x}")
        if ptype == 0:
            sname = APP_SUBTYPES.get(sub, f"0x{sub:02x}")
        elif ptype == 1:
            sname = DATA_SUBTYPES.get(sub, f"0x{sub:02x}")
        else:
            sname = f"0x{sub:02x}"
        region = data[off: off + size]
        if ptype == 0:
            d = app_desc(region)
            info = "empty/erased" if d is None else f"project='{d[0]}' ver='{d[1]}' idf='{d[2]}' built {d[3]} {d[4]}"
        else:
            used = len(region) - region.count(0xFF)
            info = f"{used} non-0xFF bytes"
        print(f"  {name:<16}{tname:<6}{sname:<10}{off:>#10x}{size:>#10x}  {info}")


if __name__ == "__main__":
    main()

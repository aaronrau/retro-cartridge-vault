#!/usr/bin/env python3
"""
Build, verify, version-package, and publish Retro Cartridge Library binaries.

Usage:
  python3 library/build_library.py                     # Build all 5 games + library & update catalog.json
  python3 library/build_library.py --game monvale      # Build only Monster Vale & update catalog.json
  python3 library/build_library.py --skip-build        # Re-index existing build/*.bin files into catalog.json
  python3 library/build_library.py --bump monvale 2.1.0 --note "NEW MYTHIC BOSS" --web-note "Added mythic boss event"
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG_PATH = ROOT / "library" / "catalog.json"
DIST_DIR = ROOT / "library" / "dist"
IDF_EXPORT = ROOT / "sdk" / "esp-idf" / "export.sh"

ESP_APP_DESC_MAGIC = 0xABCD5432


def read_esp_app_desc(bin_path: Path):
    """Extract (project_name, version) from an ESP-IDF app .bin image header."""
    data = bin_path.read_bytes()
    # esp_image_header_t (24B) + esp_image_segment_header_t (8B) = offset 32 (0x20)
    if len(data) < 0x120:
        raise ValueError(f"{bin_path} too small ({len(data)} bytes)")
    magic = struct.unpack_from("<I", data, 0x20)[0]
    if magic != ESP_APP_DESC_MAGIC:
        raise ValueError(f"{bin_path}: bad esp_app_desc magic 0x{magic:08x}")
    ver = data[0x30:0x50].split(b"\x00", 1)[0].decode("utf-8", "replace")
    proj = data[0x50:0x70].split(b"\x00", 1)[0].decode("utf-8", "replace")
    sha = hashlib.sha256(data).hexdigest()
    return proj, ver, len(data), sha


def build_idf_project(project_dir: Path, clean_sdkconfig: bool = False):
    if clean_sdkconfig:
        sc = project_dir / "sdkconfig"
        if sc.exists():
            sc.unlink()
    cmd = f'. "{IDF_EXPORT}" >/dev/null && cd "{project_dir}" && idf.py build'
    print(f"== Building {project_dir.relative_to(ROOT)} ...")
    res = subprocess.run(["bash", "-c", cmd], check=False)
    if res.returncode != 0:
        sys.exit(f"Build failed for {project_dir}")


def bump_game_version(cat: dict, game_id: str, new_ver: str, dev_note: str, web_note: str):
    target = next((g for g in cat["games"] if g["id"] == game_id), None)
    if not target:
        sys.exit(f"Unknown game id: {game_id}")
    cmake = ROOT / target["project_dir"] / "CMakeLists.txt"
    txt = cmake.read_text()
    if re.search(r'set\(PROJECT_VER\s+"[^"]+"\)', txt):
        txt = re.sub(r'set\(PROJECT_VER\s+"[^"]+"\)', f'set(PROJECT_VER "{new_ver}")', txt, count=1)
    else:
        txt = re.sub(r'(cmake_minimum_required\([^\n]+\)\n)', rf'\1set(PROJECT_VER "{new_ver}")\n', txt, count=1)
    cmake.write_text(txt)

    today = datetime.date.today().isoformat()
    target["version"] = new_ver
    target["is_new_update"] = True
    target["updated_at"] = today
    if dev_note:
        dnote = dev_note.strip().upper()[:22]
        target["device_notes"] = [dnote] + [n for n in target.get("device_notes", []) if n != dnote][:4]
    wnote = web_note.strip() if web_note else (dev_note.strip() if dev_note else f"Updated to v{new_ver}")
    target["whats_new"] = [wnote] + target.get("whats_new", [])[:3]
    target.setdefault("history", []).insert(0, {
        "version": new_ver,
        "date": today,
        "title": f"Update v{new_ver}",
        "changes": [wnote],
    })
    print(f"== Bumped {game_id} -> v{new_ver} in {cmake.relative_to(ROOT)} and catalog.json")


def package_game(g: dict):
    pdir = ROOT / g["project_dir"]
    bin_path = pdir / "build" / f"{g['id']}.bin"
    if not bin_path.exists():
        sys.exit(f"Missing built binary: {bin_path}")
    proj, ver, size, sha = read_esp_app_desc(bin_path)
    if proj != g["id"]:
        print(f"WARNING: {bin_path} project_name={proj} != id={g['id']}")

    ver_dir = DIST_DIR / g["id"] / ver
    ver_dir.mkdir(parents=True, exist_ok=True)
    tmp_ver = ver_dir / f".{g['id']}.bin.tmp"
    shutil.copy2(bin_path, tmp_ver)
    os.replace(tmp_ver, ver_dir / f"{g['id']}.bin")

    tmp_lat = DIST_DIR / g["id"] / ".latest.bin.tmp"
    shutil.copy2(bin_path, tmp_lat)
    os.replace(tmp_lat, DIST_DIR / g["id"] / "latest.bin")

    g["version"] = ver
    g["size"] = size
    g["sha256"] = sha
    g["updated_at"] = datetime.date.today().isoformat()
    print(f"   Packaged {g['id']:10s} v{ver:8s}  {size:7d} B  sha256={sha[:16]}...")


def main():
    ap = argparse.ArgumentParser(description="Build & package Retro Cartridge Library")
    ap.add_argument("--game", action="append", help="Build only specific game id(s) (repeatable)")
    ap.add_argument("--no-library", action="store_true", help="Skip building games/library firmware")
    ap.add_argument("--skip-build", action="store_true", help="Only inspect & package already-built .bin files")
    ap.add_argument("--reconfigure", action="store_true", help="Delete sdkconfig before building so sdkconfig.defaults apply")
    ap.add_argument("--bump", nargs=2, metavar=("GAME_ID", "NEW_VER"), help="Bump game version & publish update")
    ap.add_argument("--note", default="", help="Short uppercase watch release note (<=22 chars)")
    ap.add_argument("--web-note", default="", help="Detailed web release note")
    args = ap.parse_args()

    cat = json.loads(CATALOG_PATH.read_text())

    if args.bump:
        gid, new_ver = args.bump
        bump_game_version(cat, gid, new_ver, args.note, args.web_note)
        CATALOG_PATH.write_text(json.dumps(cat, indent=2) + "\n")
        if not args.game:
            args.game = [gid]
            args.no_library = True

    selected = set(args.game) if args.game else {g["id"] for g in cat["games"]}

    if not args.skip_build:
        for g in cat["games"]:
            if g["id"] in selected:
                build_idf_project(ROOT / g["project_dir"], clean_sdkconfig=args.reconfigure)
        if not args.no_library:
            build_idf_project(ROOT / "games" / "library", clean_sdkconfig=args.reconfigure)

    DIST_DIR.mkdir(parents=True, exist_ok=True)
    for g in cat["games"]:
        bin_path = ROOT / g["project_dir"] / "build" / f"{g['id']}.bin"
        if g["id"] in selected or bin_path.exists():
            if bin_path.exists():
                package_game(g)

    lib_bin = ROOT / "games" / "library" / "build" / "library.bin"
    if lib_bin.exists():
        _, lver, lsize, lsha = read_esp_app_desc(lib_bin)
        cat["library_version"] = lver
        cat["library_size"] = lsize
        cat["library_sha256"] = lsha
        print(f"   Library  {'library':10s} v{lver:8s}  {lsize:7d} B  sha256={lsha[:16]}...")

    tmp_cat = CATALOG_PATH.with_suffix(".json.tmp")
    tmp_cat.write_text(json.dumps(cat, indent=2) + "\n")
    os.replace(tmp_cat, CATALOG_PATH)
    print(f"== Catalog updated: {CATALOG_PATH.relative_to(ROOT)}")


if __name__ == "__main__":
    main()

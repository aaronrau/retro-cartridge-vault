#!/usr/bin/env bash
# Flash the Retro Cartridge Library or any compatible game onto one board, picked by its MAC.
#
#   tools/flash_board.sh MAC [library|monvale|minigp|ringroad|lamplight|chomp|gigawatt|cryptrush|warpdrift]
#
# Uses the unified 16 MB Retro Cartridge partition table (games/common/partitions.csv):
#   - 'library' flashes bootloader + unified partition table + Retro Cartridge Library into
#     factory (0x3D0000) and resets otadata so the watch boots into the Library.
#   - Any game flashes the Library into factory (if built), writes the game cartridge into
#     ota_0 (0x550000), and switches otadata to ota_0 so you boot into the game while keeping
#     the Retro Cartridge Library permanently available via MENU -> LIBRARY or holding BOOT+PWR.
#   - Every game's save partition (pet, mon, kart, lamp, city) and Chomp's model are preserved.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MAC="$(echo "${1:-}" | tr 'a-f' 'A-F')"
[[ "$MAC" =~ ^([0-9A-F]{2}:){5}[0-9A-F]{2}$ ]] || {
    echo "usage: $0 MAC [library|monvale|minigp|ringroad|lamplight|chomp|gigawatt|cryptrush|warpdrift]"; exit 1; }

TARGET="${2:-}"
case "$TARGET" in
    library)   GAME="games/library" ;;
    ringroad)  GAME="games/open-world/ringroad" ;;
    chomp)     GAME="games/virtual-pet/chomp" ;;
    lamplight) GAME="games/rpg/lamplight" ;;
    minigp)    GAME="games/racing/minigp" ;;
    monvale)   GAME="games/rpg/monvale" ;;
    gigawatt)  GAME="games/platformer/gigawatt" ;;
    cryptrush) GAME="games/dungeon/cryptrush" ;;
    warpdrift) GAME="games/space/warpdrift" ;;
    nightheist) GAME="games/stealth/nightheist" ;;
    isekai)     GAME="games/story/isekai" ;;
    novawing)   GAME="games/shooter/novawing" ;;
    botanica)   GAME="games/sim/botanica" ;;
    discodrop)  GAME="games/puzzle/discodrop" ;;
    pingpong)   GAME="games/sports/pingpong" ;;
    hamstersky) GAME="games/arcade/hamstersky" ;;
    ventbuddy)  GAME="games/virtual-pet/ventbuddy" ;;
    pawpounce)   GAME="games/arcade/pawpounce" ;;
    gamedemo)    GAME="games/demo/gamedemo" ;;
    pocketwatch) GAME="games/sim/pocketwatch" ;;
    *) echo "usage: $0 MAC [library|monvale|minigp|ringroad|lamplight|chomp|gigawatt|cryptrush|warpdrift|nightheist|isekai|novawing|botanica|discodrop|pingpong|hamstersky|ventbuddy|pawpounce|gamedemo|pocketwatch]"; exit 1 ;;
esac

PORT="/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_${MAC}-if00"
if [ ! -e "$PORT" ]; then
    echo "The board with MAC $MAC is not plugged in. Connected boards:"
    ls /dev/serial/by-id/ 2>/dev/null || echo "  (none)"
    exit 1
fi
echo "== Board $MAC is on $(readlink -f "$PORT")"

BACKUP="$(ls -d "$ROOT"/backups/*_"$(echo "$MAC" | tr -d ':')"/ 2>/dev/null | sort | head -1 || true)"
BACKUP="${BACKUP%/}"
[ -n "$BACKUP" ] && [ -f "$BACKUP/SHA256SUMS" ] || {
    echo "!! No backup of $MAC in backups/: run tools/backup_flash.sh first. Not writing flash."; exit 1; }
echo "== Checking its original backup: $BACKUP"
(cd "$BACKUP" && sha256sum -c SHA256SUMS) || { echo "!! Backup damaged: not writing flash."; exit 1; }

# shellcheck disable=SC1091
. "$ROOT/sdk/esp-idf/export.sh" >/dev/null

if [ "$TARGET" = "library" ]; then
    cd "$ROOT/games/library"
    idf.py build
    idf.py -p "$PORT" flash
    otatool.py -p "$PORT" erase_otadata
    echo "== Retro Cartridge Library is installed on $MAC (booting into Library)"
else
    # Ensure Library firmware exists in factory too so MENU -> LIBRARY / BOOT+PWR always works
    if [ ! -f "$ROOT/games/library/build/library.bin" ]; then
        echo "== Building permanent Retro Cartridge Library first..."
        (cd "$ROOT/games/library" && idf.py build)
    fi
    cd "$ROOT/$GAME"
    idf.py build
    FLASH_ARGS=(
        0x0      "$ROOT/games/library/build/bootloader/bootloader.bin"
        0x8000   "$ROOT/games/library/build/partition_table/partition-table.bin"
        0x3D0000 "$ROOT/games/library/build/library.bin"
        0x550000 "$ROOT/$GAME/build/${TARGET}.bin"
    )
    if [ "$TARGET" = "chomp" ] && [ -f "$ROOT/games/virtual-pet/chomp/build/srmodels/srmodels.bin" ]; then
        FLASH_ARGS+=(0x110000 "$ROOT/games/virtual-pet/chomp/build/srmodels/srmodels.bin")
    fi
    python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before default_reset --after hard_reset \
        write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB "${FLASH_ARGS[@]}"
    otatool.py -p "$PORT" switch_ota_partition --slot 0
    echo "== $GAME (ota_0) + Retro Cartridge Library (factory) installed on $MAC"
fi

# Always refresh library/dist/ and library/catalog.json SHA-256 checksums after building
if [ -f "$ROOT/library/build_library.py" ]; then
    python3 "$ROOT/library/build_library.py" --skip-build
fi

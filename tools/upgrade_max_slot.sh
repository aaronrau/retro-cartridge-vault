#!/usr/bin/env bash
# Upgrade an ESP32-S3 Retro Cartridge Vault watch to the Max-Capacity 10.0 MB Game Slot layout
# while maintaining the permanent Retro Cartridge Library OS (factory @ 0x3D0000), Wi-Fi NVS creds,
# Chomp's MultiNet7 speech model (0x110000), and all 12 persistent save partitions untouched!
#
# Usage:
#   ./tools/upgrade_max_slot.sh                         # Auto-detect watch, flash 10 MB table + Library OS, boot Library
#   ./tools/upgrade_max_slot.sh C4:9E:7E:10:BB:90       # Target a specific board by MAC (or /dev/ttyACM0)
#   ./tools/upgrade_max_slot.sh --wipe-slot             # Also clear ota_0 so full 10.0 / 10.0 MB shows free
#   ./tools/upgrade_max_slot.sh --game <id>             # Upgrade + flash <id> into 10 MB ota_0 and boot it
#   ./tools/upgrade_max_slot.sh --revert                # Restore standard dual-slot 1.5 MB x 2 layout (partitions.csv)
#   ./tools/upgrade_max_slot.sh --build                 # Force rebuild of Library OS before flashing
#
# If /dev/ttyACM0 requires dialout group membership in the current shell:
#   sg dialout -c './tools/upgrade_max_slot.sh [args...]'
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PT_MAX="$ROOT/games/common/partitions_max.csv"
PT_STD="$ROOT/games/common/partitions.csv"

PORT=""
MAC=""
GAME_ID=""
WIPE_SLOT=0
REVERT=0
FORCE_BUILD=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --wipe-slot) WIPE_SLOT=1; shift ;;
        --revert)    REVERT=1; shift ;;
        --build)     FORCE_BUILD=1; shift ;;
        --game)      GAME_ID="${2:-}"; shift 2 ;;
        -h|--help)
            sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        /dev/*)      PORT="$1"; shift ;;
        *)
            MAC="$(echo "$1" | tr 'a-f' 'A-F')"
            if [[ "$MAC" =~ ^([0-9A-F]{2}:){5}[0-9A-F]{2}$ ]]; then
                PORT="/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_${MAC}-if00"
            else
                echo "Unknown argument: $1 (pass MAC AA:BB:CC:DD:EE:FF, /dev/tty*, --wipe-slot, --game <id>, --revert, or --build)"
                exit 1
            fi
            shift
            ;;
    esac
done

if [[ -z "$PORT" ]]; then
    PORT="$(ls /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_* 2>/dev/null | head -1 || true)"
fi
if [[ -z "$PORT" || ! -e "$PORT" ]]; then
    echo "!! No ESP32-S3 board detected. Plug in a watch or pass its MAC / /dev/tty* port."
    ls -la /dev/serial/by-id/ 2>/dev/null || true
    exit 1
fi
if [[ ! -r "$PORT" || ! -w "$PORT" ]]; then
    echo "!! No read/write permission on $PORT ($(readlink -f "$PORT"))."
    echo "   Run: sg dialout -c '$0 $*'"
    exit 1
fi

echo "== Target board: $PORT -> $(readlink -f "$PORT")"

# shellcheck disable=SC1091
. "$ROOT/sdk/esp-idf/export.sh" >/dev/null

# Ensure Library OS firmware (with single-slot 10 MB OTA + live free space UI) is built
LIB_BIN="$ROOT/games/library/build/library.bin"
if [[ "$FORCE_BUILD" -eq 1 || ! -f "$LIB_BIN" ]]; then
    echo "== Building Retro Cartridge Library OS (games/library)..."
    (cd "$ROOT/games/library" && idf.py build)
fi

PT_CSV="$PT_MAX"
MODE_LABEL="MAX-CAPACITY 10.0 MB GAME SLOT (factory 1.5 MB + ota_0 10.0 MB)"
if [[ "$REVERT" -eq 1 ]]; then
    PT_CSV="$PT_STD"
    MODE_LABEL="STANDARD DUAL-SLOT 1.5 MB x 2 (factory 1.5 MB + ota_0/ota_1 1.5 MB)"
fi

TMP_PT="$(mktemp /tmp/retrocart-pt-XXXXXX.bin)"
trap 'rm -f "$TMP_PT"' EXIT

echo "== Compiling partition table: $(basename "$PT_CSV") -> $MODE_LABEL"
python "$IDF_PATH/components/partition_table/gen_esp32part.py" "$PT_CSV" "$TMP_PT"

FLASH_ARGS=(
    0x8000   "$TMP_PT"
    0x3D0000 "$LIB_BIN"
)

GAME_BIN=""
if [[ -n "$GAME_ID" ]]; then
    GAME_DIR="$(python3 - "$ROOT" "$GAME_ID" <<'EOF'
import json, sys
from pathlib import Path
root, gid = Path(sys.argv[1]), sys.argv[2]
cat = json.loads((root / "library" / "catalog.json").read_text())
g = next((x for x in cat["games"] if x["id"] == gid), None)
if g:
    print(g["project_dir"])
EOF
)"
    if [[ -z "$GAME_DIR" ]]; then
        echo "!! Unknown game id '$GAME_ID' (not found in library/catalog.json)"
        exit 1
    fi
    GAME_BIN="$ROOT/$GAME_DIR/build/${GAME_ID}.bin"
    if [[ "$FORCE_BUILD" -eq 1 || ! -f "$GAME_BIN" ]]; then
        echo "== Building $GAME_ID ($GAME_DIR)..."
        (cd "$ROOT/$GAME_DIR" && idf.py build)
    fi
    GSZ="$(stat -c%s "$GAME_BIN")"
    MAX_SZ=$(( REVERT == 1 ? 1572864 : 10485760 ))
    if (( GSZ > MAX_SZ )); then
        echo "!! $GAME_BIN ($GSZ B) exceeds target slot size ($MAX_SZ B)!"
        exit 1
    fi
    FLASH_ARGS+=(0x550000 "$GAME_BIN")
fi

echo "== Flashing partition table (0x8000) + Library OS (0x3D0000)${GAME_BIN:+ + $GAME_ID (0x550000)}..."
echo "   Preserving nvs (0x009000), Chomp model (0x110000), pet (0x3C0000), and flora..city saves (0xF50000-0xFF0000)."
python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before default_reset --after no_reset \
    write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB "${FLASH_ARGS[@]}"

if [[ "$REVERT" -eq 0 ]]; then
    # Clear stale old ota_1 header (0x6D0000) so no phantom image sits inside the expanded 10 MB ota_0 slot
    echo "== Clearing stale old ota_1 header at 0x6D0000..."
    python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before no_reset --after no_reset \
        erase_region 0x6D0000 0x1000
fi

if [[ "$WIPE_SLOT" -eq 1 && -z "$GAME_BIN" ]]; then
    echo "== Wiping ota_0 game header at 0x550000 so full 10.0 MB slot is free..."
    python -m esptool --chip esp32s3 -p "$PORT" -b 460800 --before no_reset --after no_reset \
        erase_region 0x550000 0x1000
fi

if [[ -n "$GAME_BIN" ]]; then
    echo "== Resetting otadata and switching active boot slot -> ota_0 ($GAME_ID)..."
    otatool.py -p "$PORT" erase_otadata
    otatool.py -p "$PORT" switch_ota_partition --slot 0
else
    echo "== Resetting otadata so device boots straight into Retro Cartridge Library OS..."
    otatool.py -p "$PORT" erase_otadata
fi

# Refresh library/catalog.json checksums to stay 100% synced
if [[ -f "$ROOT/library/build_library.py" ]]; then
    python3 "$ROOT/library/build_library.py" --skip-build
fi

echo
echo "== DONE! $MODE_LABEL active on $PORT."
echo "   Library OS boots from factory (0x3D0000) and displays live free game slot space on screen."

#!/usr/bin/env bash
# Full, verified, read-only backup of the ESP32-S3 flash (bootloader, partition
# table, factory app, NVS, PHY calibration, and every data partition: all 16 MB).
#
#   tools/backup_flash.sh [port]
#
# Writes backups/<timestamp>_<mac>/ with:
#   full_flash.bin      raw image of the entire flash chip (read twice, hashes compared)
#   chip_info.txt       esptool flash-id output (MAC, chip rev, flash/PSRAM size)
#   efuse_summary.txt   espefuse summary (READ ONLY, nothing is burned)
#   partitions.txt      decoded partition table + app descriptors
#   SHA256SUMS          checksums used by restore_flash.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ESPTOOL="$ROOT/.venv-tools/bin/esptool"
ESPEFUSE="$ROOT/.venv-tools/bin/espefuse"
PY="$ROOT/.venv-tools/bin/python"
DEFAULT_PORT="$(ls /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_* 2>/dev/null | head -1 || true)"
PORT="${1:-${PORT:-${DEFAULT_PORT:-/dev/ttyACM0}}}"
BAUD="${BAUD:-921600}"

[ -e "$PORT" ] || { echo "Port $PORT not found. Is the board plugged in?"; exit 1; }
[ -r "$PORT" ] && [ -w "$PORT" ] || { echo "No permission on $PORT. Run: sudo usermod -aG dialout \$USER (then re-login, or prefix with: sg dialout -c ...)"; exit 1; }

echo "== Identifying chip on $PORT"
INFO="$("$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" flash-id 2>&1)"
echo "$INFO"
MAC="$(echo "$INFO" | grep -m1 -oiE 'MAC: *([0-9a-f]{2}:){5}[0-9a-f]{2}' | awk '{print $2}' | tr -d ':' | tr 'a-f' 'A-F')"
[ -n "$MAC" ] || { echo "Could not read MAC address; aborting."; exit 1; }

OUT="$ROOT/backups/$(date +%Y%m%d-%H%M%S)_${MAC}"
mkdir -p "$OUT"
echo "$INFO" > "$OUT/chip_info.txt"

echo "== Reading eFuse summary (read-only)"
"$ESPEFUSE" --chip esp32s3 --port "$PORT" summary > "$OUT/efuse_summary.txt" 2>&1 || echo "(espefuse summary failed, continuing)"

echo "== Reading entire flash (pass 1/2)"
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" read-flash 0 ALL "$OUT/full_flash.bin"
echo "== Reading entire flash (pass 2/2, for verification)"
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" read-flash 0 ALL "$OUT/.verify.bin"

H1="$(sha256sum "$OUT/full_flash.bin" | cut -d' ' -f1)"
H2="$(sha256sum "$OUT/.verify.bin" | cut -d' ' -f1)"
if [ "$H1" != "$H2" ]; then
    echo "!! The two reads differ ($H1 vs $H2). Backup NOT trustworthy. Keeping both for inspection."
    mv "$OUT/.verify.bin" "$OUT/full_flash_pass2.bin"
    exit 2
fi
rm -f "$OUT/.verify.bin"
echo "== Both reads identical: $H1"

"$PY" -I "$ROOT/tools/parse_partitions.py" "$OUT/full_flash.bin" | tee "$OUT/partitions.txt"

(cd "$OUT" && sha256sum full_flash.bin > SHA256SUMS)
chmod a-w "$OUT"/*
echo
echo "Backup complete: $OUT"
echo "Restore with:    tools/restore_flash.sh \"$OUT\""

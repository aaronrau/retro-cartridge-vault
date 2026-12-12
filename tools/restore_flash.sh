#!/usr/bin/env bash
# Restore the original factory firmware from a backup made by backup_flash.sh.
#
#   tools/restore_flash.sh [backup_dir] [port]
#
# With no backup_dir it uses the oldest backup of the connected board (matched by MAC):
# that board's original factory image.
# Writes the full 16 MB image byte-for-byte at offset 0 (flash header kept as-is),
# then has the ROM loader hash-verify every written region before rebooting.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ESPTOOL="$ROOT/.venv-tools/bin/esptool"
DEFAULT_PORT="$(ls /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_* 2>/dev/null | head -1 || true)"
PORT="${2:-${PORT:-${DEFAULT_PORT:-/dev/ttyACM0}}}"
BAUD="${BAUD:-921600}"
[ -e "$PORT" ] || { echo "Port $PORT not found."; exit 1; }

INFO="$("$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" flash-id 2>&1)"
HAVE_MAC="$(echo "$INFO" | grep -m1 -oiE 'MAC: *([0-9a-f]{2}:){5}[0-9a-f]{2}' | awk '{print $2}' | tr 'a-f' 'A-F')"
[ -n "$HAVE_MAC" ] || { echo "Could not read the board's MAC address; aborting."; exit 1; }

if [ -n "${1:-}" ]; then
    BACKUP="$1"
else   # the oldest backup of this board (directory names end in the MAC without colons)
    BACKUP="$(ls -d "$ROOT"/backups/*_"$(echo "$HAVE_MAC" | tr -d ':')"/ 2>/dev/null | sort | head -1 || true)"
fi
BACKUP="${BACKUP%/}"
[ -n "$BACKUP" ] && [ -f "$BACKUP/full_flash.bin" ] || {
    echo "No backup of the board with MAC $HAVE_MAC found. Backups:"; ls -d "$ROOT"/backups/*/ 2>/dev/null; exit 1; }

echo "== Checking backup integrity: $BACKUP"
(cd "$BACKUP" && sha256sum -c SHA256SUMS)

WANT_MAC="$(grep -m1 -oiE 'MAC: *([0-9a-f]{2}:){5}[0-9a-f]{2}' "$BACKUP/chip_info.txt" | awk '{print $2}' | tr 'a-f' 'A-F')"
echo "   backup taken from MAC $WANT_MAC, connected board is MAC $HAVE_MAC"
if [ "$WANT_MAC" != "$HAVE_MAC" ] && [ "${FORCE:-0}" != "1" ]; then
    echo "!! This backup came from a different board. Re-run with FORCE=1 to write it anyway."
    exit 1
fi

SIZE=$(stat -c %s "$BACKUP/full_flash.bin")
echo "== Writing $SIZE bytes to flash at 0x0 (this replaces the custom firmware)"
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" --after no-reset \
    write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 "$BACKUP/full_flash.bin"

echo "== Verifying flash contents against the backup"
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" verify-flash 0x0 "$BACKUP/full_flash.bin"

echo "== Rebooting into the original firmware"
"$ESPTOOL" --chip esp32s3 --port "$PORT" --baud "$BAUD" run >/dev/null 2>&1 || true
echo "Restore complete."

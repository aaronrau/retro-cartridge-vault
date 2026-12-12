#!/usr/bin/env bash
# Start this computer's 2.4 GHz Wi-Fi Game Library AP (RETROCART-VAULT) and HTTP/UDP Server.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SSID="${1:-RETROCART-VAULT}"
PASS="${2:-retrocart88}"
PORT="${3:-8088}"

IFACE="$(nmcli -t -f DEVICE,TYPE dev | awk -F: '$2=="wifi"{print $1; exit}')"
if [ -n "$IFACE" ]; then
    echo "== Starting 2.4 GHz Wi-Fi AP '$SSID' on $IFACE..."
    nmcli device wifi hotspot ifname "$IFACE" band bg ssid "$SSID" password "$PASS" || true
    ip -4 addr show "$IFACE" | grep inet || true
else
    echo "== No Wi-Fi adapter found; serving over LAN only."
fi

exec python3 "$ROOT/library/server.py" --host 0.0.0.0 --port "$PORT"

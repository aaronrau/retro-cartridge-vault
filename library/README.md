# Retro Cartridge Vault — Wi-Fi Game Library & Web Shelf

Host server, retro cartridge Web UI, versioned firmware packager, and permanent ESP32-S3 Retro Cartridge Library OS for all 5 watch games (**Monster Vale**, **Mini GP**, **Ring Road**, **Lamplight**, **Chomp**).

## Quick Start

1. **Build & package all games + Library OS** (extracts semantic `PROJECT_VER` + SHA-256 into `library/catalog.json` and `library/dist/`):
   ```bash
   python3 library/build_library.py
   ```

2. **Start the Wi-Fi Cartridge Server & Web Shelf**:
   ```bash
   ./library/start_wifi_host.sh              # Starts 2.4 GHz AP 'RETROCART-VAULT' + HTTP/UDP server
   # or LAN-only:
   python3 library/server.py --host 0.0.0.0 --port 8088
   ```
   - **Web UI**: `http://localhost:8088/` (or `http://<your-computer-lan-ip>:8088/` from any phone/PC on Wi-Fi)
   - **Device API**: `/api/device/catalog.json` + `/api/games/<id>.bin` + UDP LAN auto-discovery on port `8089`

3. **Connect your ESP32-S3 watch over Wi-Fi**:
   - From **any running game**, **hold `PWR` for 1.5 s** (consistent across all 5 games!) or tap **`LIBRARY`** in Settings/Menu (hardware fallback: hold `BOOT` for 2 s at power-on).
   - On the watch Library screen, short-tap the physical **`PWR`** button to open **Wi-Fi Setup → `WIFI SETUP AP`**, join Wi-Fi **`RETROCART-SETUP`**, open `http://192.168.4.1`, and enter your 2.4 GHz Wi-Fi SSID/password + server URL (`RETROCART-VAULT` / `retrocart88` / `http://10.42.0.1:8088` when using `start_wifi_host.sh`).
   - Or configure over USB serial (`wifi <SSID> <PASS>` and `server http://<LAN_IP>:8088`).

4. **Browse, confirm installs, and manage saved data**:
   - **Scroll left and right** across the clean retro cartridge shelf with your finger (or tap peeking side cartridges). The currently installed game starts centered and highlighted with a green **`INSTALLED`** frame (or amber **`UPDATE!`** if newer).
   - **Tap directly on the centered cartridge** to open the confirmation screen:
     - Prompts before installing/overwriting the active game slot.
     - Automatically detects persistent save data on flash and asks whether to **keep/continue** your save or **delete/override** it, plus a **`WHAT'S NEW`** button for update notes.

## Publishing a New Game Version & Update Notes

```bash
python3 library/build_library.py --bump monvale 2.1.0 \
  --note "NEW STAR BOSS EVENT" \
  --web-note "Added Star Peaks mythic boss encounter and bonus rewards"
```
This bumps `PROJECT_VER` in `CMakeLists.txt`, appends to `library/catalog.json` (`whats_new`, `device_notes`, `history`), rebuilds & packages the `.bin` with SHA-256, and immediately displays the **`NEW!`** / **`UPD!`** badge on both the Web UI and connected watches.

## Unified 16 MB Flash Map (`games/common/partitions.csv`)

| Partition | Offset | Size | Purpose |
| :--- | :--- | :--- | :--- |
| `nvs` | `0x009000` | 20 KB | Wi-Fi credentials, server URL, installed slot metadata |
| `otadata` | `0x00E000` | 8 KB | Active boot selector (`factory` ↔ `ota_0` / `ota_1`) |
| `model` | `0x110000` | 2.69 MB | Chomp MultiNet7 speech model (preserved) |
| `pet` | `0x3C0000` | 64 KB | Chomp save log (preserved) |
| `factory` | `0x3D0000` | 1.5 MB | Permanent Retro Cartridge Library OS |
| `ota_0` / `ota_1` | `0x550000` / `0x6D0000` | 1.5 MB × 2 | Atomic rollback-safe game cartridge slots |
| `mon` / `kart` / `lamp` / `city` | `0xFC0000`–`0xFF0000` | 64 KB × 4 | Preserved save partitions for all 4 other games |

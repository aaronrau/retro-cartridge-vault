# Retro Cartridge Vault — ESP32-S3 Game OS & 8 Pixel Games

Open-source **Retro Cartridge Wi-Fi Game Library OS**, **8 pixel-art retro games**, local computer Wi-Fi server, and **Vercel Cloud Vault** targeting the round CNC aluminum **Waveshare ESP32-S3-Touch-AMOLED-1.75C** (`466×466` round AMOLED rendered at `155×155` 3× scaled).

[![Waveshare ESP32-S3-Touch-AMOLED-1.75C playing Retro Cartridge Vault](vercel-vault/public/waveshare-hand-hero.jpg)](https://www.amazon.com/Waveshare-ESP32-S3-Development-Resolution-Microphones/dp/B0GGY19TF9)

**[Buy Waveshare ESP32-S3-Touch-AMOLED-1.75C on Amazon ↗](https://www.amazon.com/Waveshare-ESP32-S3-Development-Resolution-Microphones/dp/B0GGY19TF9)** · [Official Waveshare Specs ↗](https://www.waveshare.com/esp32-s3-touch-amoled-1.75c.htm)

## Included Games & OS

| Cartridge | Path | Description |
| :--- | :--- | :--- |
| **Retro Cartridge Library OS** | `games/library/` | Permanent `factory` launcher with smooth scrollable cartridge shelf, HTTPS TLS & custom LAN IP OTA downloads, SHA-256 verification, Keep/Delete Save prompts, and built-in `RETROCART-SETUP` Wi-Fi scanner |
| **Monster Vale** | `games/rpg/monvale/` | Fantasy monster collection & PvP wager battle RPG with 64 bit-packed creatures, world map, encyclopedia, and 2P Bluetooth |
| **Mini GP** | `games/racing/minigp/` | Top-down gyro kart racer with 5 karts, 4 terrain tracks, items, drifting, and 2P Bluetooth |
| **Ring Road** | `games/open-world/ringroad/` | Open-city heist & chase driving game with jobs, police heat, paint shops, and 2P Bluetooth roam/races |
| **Lamplight** | `games/rpg/lamplight/` | Classic pixel JRPG adventure with 3 great lamps, dungeons, turn-based combat, and 2P Bluetooth co-op |
| **Chomp** | `games/virtual-pet/chomp/` | Voice-interactive virtual pet with MultiNet7 speech recognition, synthesized speech, mini-games, and 20+ antics |
| **GigaWatt** | `games/platformer/gigawatt/` | Cyberpunk City & Underground AI 1–2P BLE Arcade Platformer: 4 selectable heroes (Trump, JD Vance, Elon & Jensen — 3 outfits each), Princess Alice, steel girders & rolling barrels, Robot Terminators, Robo-Taxis, GPU power-ups, oil/datacenter slapstick, cardboard boxes & shipping containers |
| **Crypt Rush** | `games/dungeon/cryptrush/` | Fast-paced 1–2P BLE multiplayer dungeon crawler with 4 hero roles (Knight, Ranger, Mage, Cleric), monster spawners, locked vaults, 4 multi-phase bosses, Co-Op revives & 32 treasure-unlocked class weapons and armors |
| **Warp Drift** | `games/space/warpdrift/` | 1–2P BLE space combat roguelike combining 4 asymmetric starships, planetary gravity wells with Gravity Whip slingshots, splitting mineral rocks, 5-sector branching warp maps with Red Armada pursuit, live `WEP`/`SHD`/`ENG` reactor shifting, 3-phase Void Flagship boss, and 2P Co-Op + 1v1 Duel Arena |

## Repository Structure

- `games/library/` — Permanent Retro Cartridge Library OS (`factory` partition)
- `games/common/` — Unified 16 MB `partitions.csv` and shared components (`board`, `pix8`, `cartlib`, `sam`)
- `games/rpg/`, `games/racing/`, `games/open-world/`, `games/virtual-pet/`, `games/platformer/`, `games/dungeon/`, `games/space/` — Source code & PC ASan/UBSan host simulators for all 8 games
- `library/` — Local Python Wi-Fi cartridge host server, Web UI, and versioned build/SHA-256 packager (`build_library.py`)
- `vercel-vault/` — Serverless Vercel deployment (`@vercel/blob`) with public downloads & long-passcode-protected upload studio
- `tools/` — Flash, backup, restore, and serial helper scripts

## Quick Start

### 1. Run PC Host Simulators (No Hardware Needed)

**Scenario / PNG tests** (ASan/UBSan scripted runners — unchanged):
```bash
make -C games/library/host test
make -C games/rpg/monvale/host test
make -C games/platformer/gigawatt/host test
(cd games/racing/minigp/host && make && ./mg-sim scen/01_courses_and_karts.txt)
```

**Playable SDL2 watch window** (live mouse / BOOT / PWR / tilt; needs SDL2 via Homebrew):
```bash
make -C games/library/host play && games/library/host/lib-play
make -C games/rpg/monvale/host play && games/rpg/monvale/host/mv-play
make -C games/virtual-pet/chomp/host play && games/virtual-pet/chomp/host/chomp-play
```

Controls: mouse drag = touch; `B` = BOOT; `P` = PWR (hold ~1.5 s for power-hold); arrows / WASD = tilt; `Esc` = quit.  
The window draws a Waveshare-style circular AMOLED bezel in front of the framebuffer: bright glass = on-device pixels; a thin muted ring just outside the glass peeks at cropped FB content; dashed cyan ring = UI safe radius (`r≈72` on 155p). Use `--flat` for a square FB only.  
Optional headless check: `./mv-play --frames 30 --shot out.png`. Shared code lives in `games/common/hostplay/`. Every catalog title’s `host/Makefile` has a `play` target (`*-play`).

### 2. Fetch ESP-IDF 5.5 + Build & Package Firmware
```bash
./tools/fetch_resources.sh idf
./tools/fetch_resources.sh sam
python3 library/build_library.py
```

### 3. Flash a Waveshare ESP32-S3-Touch-AMOLED-1.75C
```bash
./tools/backup_flash.sh            # Optional: take a verified full 16 MB factory backup first
./tools/flash_board.sh <MAC> library
```

### 4. Connect Wi-Fi & Swap Games on the Device
- **From any game:** Hold **`PWR` (1.5 s)** to save and return to the Retro Cartridge Library.
- **Inside the Library:** Hold **`PWR`** (or long-press the screen) → **`JOIN WIFI / IP`** → join Wi-Fi **`RETROCART-SETUP`** and open **`http://192.168.4.1`** to scan nearby 2.4 GHz Wi-Fi networks and choose either the default Vercel Cloud Vault or a custom local server IP.
- **Tap any centered cartridge** to install/update over Wi-Fi (with automatic SHA-256 verification and Keep vs. Delete persistent save prompts).

## Deploying `vercel-vault/` to Vercel

See [`vercel-vault/README.md`](vercel-vault/README.md) for Vercel Blob + `UPLOAD_PASSCODE` setup instructions.

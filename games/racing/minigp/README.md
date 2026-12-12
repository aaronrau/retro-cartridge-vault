# Mini GP

A 60 fps top-down Mario Kart–style mini race car game for the Waveshare ESP32-S3-Touch-AMOLED-1.75C — playable solo against 5 smart NPC racers or head-to-head over Bluetooth LE 2-player multiplayer.

## Design Inspirations
Draws from classic and modern top-down arcade racers:
- **Mario Kart:** Position-weighted `?` item boxes (Turbo, Homing Rocket, Oil Slick, Invincible Rainbow Star, Lightning Zap), Rocket Start, Blue → Gold drift mini-turbos, and 4-course Grand Prix Cups.
- **Micro Machines / Toybox Turbos:** Readable miniature top-down karts, bold color contrast against themed terrain, and chaotic side-by-side overtaking.
- **Super Off Road / Super Skidmarks / R.C. Pro-Am:** Distinct vehicle classes (buggies that ignore mud/sand, nimble drift coupes, heavy bully trucks), sliding drift physics, and risk/reward shortcuts.

## Selectable Mini Karts (5 Classes)
| Kart | Trait | SPD | ACC | GRP | OFF |
| :--- | :--- | :---: | :---: | :---: | :---: |
| **ZIPSTER** | Balanced red all-rounder | 3 | 4 | 4 | 3 |
| **APEX GT** | Fastest tarmac formula mini | 5 | 3 | 4 | 2 |
| **DUNE BUG** | Off-road buggy — ignores sand/mud/snow drag | 3 | 4 | 3 | 5 |
| **DRIFT X** | Agile rally coupe — +35% drift mini-turbo | 4 | 5 | 5 | 3 |
| **TANKER** | Heavy monster truck — shoves rivals, resists bumps | 4 | 2 | 3 | 4 |

## Courses & Terrains (4 Circuits)
1. **SUNNY LOOP** (*Grass + Asphalt*) — Fast sweepers, red/white apex curbs, boost strips, and a grass shortcut.
2. **DUST CANYON** (*Sand + Dirt*) — Loose desert rally grip, canyon rock barriers, and mud-pit shortcuts where Dune Bug shines.
3. **FROST FJORD** (*Snow + Ice*) — Wide glassy blue ice corners made for huge drift-turbo slides and timber bridges.
4. **NEON DOCKS** (*Night Harbor*) — Technical midnight harbor chicanes, glowing cyan/magenta curbs, and high-speed boost straights.

## Controls
- **Auto-Gas:** Your kart accelerates automatically once `GO!` fires.
- **Gyroscope Wheel (default):** Twist the watch left/right like a mini steering wheel (auto-centers on every race start, gravity-stabilized for zero drift). You can switch to **Tilt** or **Touch** steering anytime in `SETTINGS`.
- **Tap Screen or `BOOT` Tap:** Fire your held power-up (or honk/hop when empty).
- **Hold Screen or `BOOT` Hold (in turns):** Drift slide to charge **Blue → Gold Mini-Turbo** sparks; hold right at `1 → GO!` for a **Rocket Start**.
- **`PWR` Tap:** Pause / Menu / Bluetooth.

## Bluetooth LE 2-Player Multiplayer
- Starts in **`AUTO LINK`** on boot with a dedicated `MINIGPMP` 128-bit GATT UUID so Mini GP watches only pair with each other.
- Open **`2P BLUETOOTH`** from the title screen (or **`PWR` → `BLUETOOTH`**) for **`AUTO LINK`**, **`HOST GAME`**, **`JOIN GAME`**, or **`TURN OFF`**.
- Supports **Single 2P Race** and **4-Track 2P Grand Prix Cup**, with toggleable **NPC Racers (`6P` pack or pure `1v1`)**, 7.5–12.5 ms BLE connection interval, forward-predicted P2 dead-reckoning, and live synced bumps, rockets, oil drops, and lightning zaps.

## Build, Simulate & Flash
```bash
# Run PC simulator tests (ASan + UBSan) and generate visual contact sheets
make -C games/racing/minigp/host
cd games/racing/minigp/host && for s in scen/*.txt; do rm -f out/save.bin; ./mg-sim "$s"; done

# Flash onto an ESP32-S3 board (preserves Chomp, Ring Road, and Lamplight saves!)
sg dialout -c "./tools/flash_board.sh <MAC> minigp"
```

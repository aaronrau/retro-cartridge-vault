# Warp Drift

1–2P BLE Space Combat Roguelike combining **gravity-well orbital dogfights**, **splitting mineral asteroid fields**, and **branching 5-sector warp jumps with live reactor power shifting** on the **Waveshare ESP32-S3-Touch-AMOLED-1.75C**.

## Features
- **4 Asymmetric Starships:**
  - **VANGUARD** (Interceptor): Twin Pulse Lasers + **Phase Blink** invulnerable warp dash.
  - **PYROCLAST** (Dreadnought): Heavy Plasma Slag Cannon + **Solar Nova** radial fire wave.
  - **SPECTRE** (Stealth): Homing Seeker Shards + **Cloak & Void Gravity Mine**.
  - **AEGIS** (Carrier): Shield-Stripping Ion Burst + **Autonomous Laser Drones & Co-Op Shield/Hull Pulse**.
- **Planetary Gravity Well & Gravity Whip:** Skim tangentially near the central planet for a cyan slingshot speed & energy boost while crushing splitting asteroids (`Large -> Medium -> Small`) for Scrap.
- **5-Sector Branching Star Map & Red Armada Pursuit:** Chart jumps through Raiders, Asteroid Belts, Ion Nebulae (which slow the advancing Red Armada), and Orbital Outpost Shops before facing the 3-Phase **Void Flagship** in Sector 5.
- **Live 1-Tap Reactor Power Shifting:** Toggle between `WEP` (rapid fire + energy regen), `SHD` (fast Shield Bubble recharge), and `ENG` (thrust + missile dodge) on the fly!
- **1P & 2P BLE Multiplayer:** Play **2P Co-Op Campaign** or **2P 1v1 Gravity-Well Duel** (first to 3 kills) over direct watch-to-watch BLE (`WARPDRFT`).

## Watch Controls
- **Tilt watch (QMI8658 Gyro/Tilt, ON by default):** Fly & steer in 360° Newtonian space (switchable to Touch Drag or Zero Tilt in Menu).
- **Tap anywhere in open space:** Fire primary weapon (hold for rapid fire).
- **Lower-left button (`WEP`/`SHD`/`ENG`):** Shift Reactor Power live.
- **Lower-right button (`SPEC`) or `BOOT` button:** Trigger Starship Special.
- **`PWR` tap:** Menu (`RESUME`, `UPGRADE`, `GYRO/DRAG`, `ZERO TILT`, `2P BLE`, `SFX`, `GUIDE`, `LIBRARY`).
- **Hold `PWR` (1.5 s):** Save & power off (next `PWR` press boots into the Library).
- **Hold `BOOT + PWR`:** Instant return to the Retro Cartridge Library OS.

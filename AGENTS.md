# AGENTS.md — ESP32-S3 Retro Cartridge Vault Repository Guidelines

This repository holds the **Retro Cartridge Wi-Fi Game Library OS** (`games/library/`), the shared cartridge runtime (`games/common/components/cartlib/`), the local Wi-Fi server & Web UI (`library/`), the Vercel Cloud Vault (`vercel-vault/`), and all 6 ESP32-S3 games (**Monster Vale**, **Mini GP**, **Ring Road**, **Lamplight**, **Chomp**, **GigaWatt**) targeting the **Waveshare ESP32-S3-Touch-AMOLED-1.75C** (`466×466` round AMOLED rendered at `155×155` 3× scaled).

---

## 1. MANDATORY RULE: Always Regenerate Checksums After Any Firmware or Game Update

**NEVER update, rebuild, or ship any game or Library binary without regenerating its SHA-256 checksum, byte size, and packaged `.bin` in `library/dist/` and `library/catalog.json`.**

Stale checksums in `library/catalog.json` or mismatched files in `library/dist/<id>/latest.bin` cause **`BAD CHECKSUM`** failures during Wi-Fi OTA installs on devices.

### Required Commands After Every Code Change

- **After updating one or more games (dev iteration):**
  ```bash
  python3 library/build_library.py --game <id> --no-library
  ```
  (Valid IDs: `monvale`, `minigp`, `ringroad`, `lamplight`, `chomp`, `gigawatt`.)

- **After publishing a new user-facing game update:**
  ```bash
  python3 library/build_library.py --bump <id> <new_ver> \
    --note "SHORT DEVICE NOTE" \
    --web-note "Detailed release note shown on the Web UI"
  ```

- **After updating `games/library/` (or after running `idf.py build` / `tools/flash_board.sh` directly):**
  ```bash
  python3 library/build_library.py --skip-build
  ```

- **After updating ALL games + Library:**
  ```bash
  python3 library/build_library.py
  ```

### Verification Before Finishing Any Firmware Task

1. Verify `library/catalog.json` matches every `library/dist/<id>/latest.bin` (and `games/library/build/library.bin`) with identical SHA-256 and byte size.
2. Never edit `library/dist/` manually without running `python3 library/build_library.py --skip-build`.
3. Keep `library/server.py` and `vercel-vault/api/download.mjs` computing live `X-Cart-Sha256` from the exact bytes streamed on `/api/games/<id>.bin`, and keep `games/library/main/net_esp.c` validating against that authoritative header.

---

## 2. Unified Partition Table & Shared `cartlib` Rules

All 6 games and the Library OS MUST share the exact same **16 MB** partition layout (`games/common/partitions.csv`) and link against `games/common/components/cartlib/`:

| Partition | Offset | Size | Purpose |
| :--- | :--- | :--- | :--- |
| `nvs` | `0x009000` | 20 KB | Wi-Fi credentials, server URL, installed cartridge metadata |
| `otadata` | `0x00E000` | 8 KB | Active boot selector (`factory` ↔ `ota_0` / `ota_1`) |
| `model` | `0x110000` | 2.69 MB | Chomp MultiNet7 speech model (**must preserve**) |
| `pet` | `0x3C0000` | 64 KB | Chomp persistent save (`PET1`) |
| `factory` | `0x3D0000` | 1.5 MB | Permanent Retro Cartridge Library OS |
| `ota_0` / `ota_1` | `0x550000` / `0x6D0000` | 1.5 MB × 2 | Atomic rollback-safe game cartridge slots |
| `giga` / `mon` / `kart` / `lamp` / `city` | `0xFB0000`–`0xFF0000` | 64 KB × 5 | Persistent saves (`GIG1` + NVS fallback, `MON1`, `KRT1`, `LMP1`, `CTY1`) |

- **Never shrink or relocate** any save partition or `model`.
- Every game must call `cartlib_init()` at startup, `cartlib_power_off()` on **Hold `PWR` (1.5 s)** (saving only when past the title/starter screen, setting next boot to `factory`, and powering off so the next `PWR` press turns on straight into the Library), and `cartlib_return_to_library()` on `MENU -> LIBRARY` / `BOOT+PWR`.

### 2b. Max-Capacity 10.0 MB Game Slot Upgrade (`partitions_max.csv`)

To unlock the **largest possible game size (up to `10.00 MB`)** while keeping the permanent **Retro Cartridge Library OS** (`factory` @ `0x3D0000`), Wi-Fi `nvs`, Chomp's `model` (`0x110000`), and all 12 persistent save partitions (`pet` + `flora`..`city`) untouched, use `games/common/partitions_max.csv` (`ota_0` @ `0x550000`, size `0xA00000` = **10.0 MB**, removing `ota_1` and reclaiming the 7.0 MB unallocated flash region; Library OS stays brick-proof because it always runs from `factory` and failed/unverified `ota_0` boots automatically fall back to `factory`).

- **Upgrade any connected watch over USB to the 10.0 MB game slot + Library OS (showing live free space):**
  ```bash
  ./tools/upgrade_max_slot.sh                     # Auto-detect watch, flash 10 MB table + Library OS, boot Library
  ./tools/upgrade_max_slot.sh --wipe-slot         # Same, and also clear ota_0 so full 10.0/10.0 MB is free
  ./tools/upgrade_max_slot.sh --game <id>         # Upgrade + flash <id> into the 10 MB ota_0 slot and boot it
  ./tools/upgrade_max_slot.sh <MAC>               # Target a specific board by MAC (or /dev/ttyACM*)
  ./tools/upgrade_max_slot.sh --revert            # Revert back to the standard 1.5 MB x 2 dual-slot layout
  ```
  *(If `/dev/ttyACM*` requires `dialout` group membership in the current shell, wrap with `sg dialout -c './tools/upgrade_max_slot.sh ...'`.)*

- **Building a large game (>1.5 MB, up to 10.0 MB):**
  1. In the game's `sdkconfig.defaults`, point the custom partition table to `partitions_max.csv`:
     ```ini
     CONFIG_PARTITION_TABLE_CUSTOM=y
     CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="../../common/partitions_max.csv"
     ```
  2. Build and package normally via `python3 library/build_library.py --game <id>`.
  3. Standard 1.5 MB watches will automatically block installing `>1.5 MB` games in the Library OS with `GAME TOO LARGE / NEED X.XMB SLOT`; upgraded 10.0 MB watches display their live free space (`FREE X.X / 10.0MB`) and install games up to `10.0 MB` over Wi-Fi OTA or USB (`./tools/upgrade_max_slot.sh --game <id>` or `./tools/flash_board.sh <MAC> <id>`).

---

## 3. UI & Circular AMOLED Display Constraints

- Logical framebuffer is **`155×155`** (`VIEW_R = 74`, center `(77, 77)`), upscaled 3× onto the round `466×466` AMOLED display.
- Keep all text, buttons, and icons strictly inside the circular safe radius (`r <= 72` around `(77, 77)`).
- Verify UI changes in the PC host simulator first (with ASan/UBSan and visual inspection of generated PNGs):
  ```bash
  make -C games/library/host test
  make -C games/rpg/monvale/host test
  make -C games/platformer/gigawatt/host test
  (cd games/racing/minigp/host && make && ./mg-sim scen/01_courses_and_karts.txt)
  (cd games/open-world/ringroad/host && make && ./rr-sim scen/00_screens.txt)
  (cd games/rpg/lamplight/host && make && ./lamp-sim scen/00_screens.txt)
  (cd games/virtual-pet/chomp/host && make && ./chomp-sim scen/01_hatch.txt)
  ```

---

## 4. Security & Secrets Hygiene

- **Never commit** flash dumps (`backups/`), personal board MAC inventories (`boards/`), `.env` / `.env.local` files, `.vercel/` metadata, `UPLOAD_PASSCODE`, or `BLOB_READ_WRITE_TOKEN`.
- Always flash hardware sequentially (never run concurrent `esptool` invocations).

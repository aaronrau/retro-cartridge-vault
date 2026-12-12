# Monster Vale (`games/rpg/monvale`)

A fantasy Pokémon-style **64-creature** explorer, tamer, Encyclopedia, and 2-Player Bluetooth LE **Monster-Betting PvP** game for the Waveshare **ESP32-S3-Touch-AMOLED-1.75C**.

## Highlights
- **64 Unique Bit-Packed Fantasy Creatures (`#01..#64`)** ([mons.h](main/mons.h), [mons.c](main/mons.c)):
  - Stored in a compact **13-byte/species bit-packed Flash ROM table** (`832 bytes` total) encoding element (3b), rarity (2b), biome (3b), silhouette shape (4b), visual trait (4b), and quantized HP/ATK/DEF/SPD stats.
  - **12-byte bitmask type table** (`ELEM_STRONG_MASK` / `ELEM_WEAK_MASK`) drives both combat effectiveness (`1.5× SUPER` / `0.65×`) and Encyclopedia strengths/weaknesses.
  - **4-slot LRU 16×16 procedural sprite cache** (`1 KB` RAM total for all 64 species).
  - **32-bit bit-packed creature save codec** (`4 bytes` per owned creature) + **two 64-bit Encyclopedia discovery bitmasks** (`dex_seen` & `dex_caught` = `16 bytes` total), allowing you to **catch and save all 64 creatures** in a single `288-byte` flash log record (`mon` partition at `0xFC0000`).
- **Explore the 48×48 Fantasy World**:
  - Start in **Sanctuary Camp** with a free Healing Shrine and an **Explore Signpost** (`GO EXPLORE! CATCH ALL 64!`), surrounded by tall wild grass from all 4 biomes (**Meadow**, **Ember**, **Lagoon**, **Stars**) and 4 safe NPC Tamers (**PIP**, **KAI**, **MIRA**, **VEX** — losing costs nothing).
- **Controls & Navigation**:
  - **Touch/Hold Map**: Smooth 4-way walking.
  - **Side `BOOT` Button**: Opens the **64-Creature Encyclopedia (`DEX`)** directly (browse `<` / `>` by 1 or `<<` / `>>` by 8; shows stats, attack power, strengths `+`, weaknesses `-`, or biome clues for unseen silhouettes).
  - **Lower-Left `MAP` Button**: Opens the live 48×48 color **World Map** showing all 4 biomes, NPCs, your blinking dot, P2's live teal dot, and a quick **`DEX`** button.
  - **Lower-Right `MENU` Button**: Opens the **System Menu** (`DEX`, `MY TEAM`, `2P LINK`, `SND`, `BACK`).
- **Clean 3-Button Combat & Walk-Into-P2 Monster Betting**:
  - Just 3 bottom buttons (**Wild**: `HIT` | `CATCH %` | `RUN`; **NPC**: `HIT` | `POWER`/`HEAL` | `RUN`; **PvP**: `HIT` | `POWER`/`HEAL` | `SWAP`).
  - Walk into Player 2 in the world to start a bet fight: P2's watch pops straight to **`WIN <MON> / TAP 1 TO BET:`** (1 tap for P2, `GO!` for P1); winner permanently claims the loser's monster.

## Build & Flash
```bash
sg dialout -c "./tools/flash_board.sh <MAC> monvale"
```

## PC Simulator
```bash
make -C games/rpg/monvale/host test
```

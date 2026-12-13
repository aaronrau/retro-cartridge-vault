# Crypt Rush — 1–2P BLE Fast-Paced Multiplayer Dungeon Crawler

100% original fast-paced arcade dungeon crawler for the **Waveshare ESP32-S3-Touch-AMOLED-1.75C** (`466×466` round AMOLED rendered at `155×155` 3× scaled).

## 4 Hero Classes & Co-Op Roles
- **KNIGHT (`TANK / CLEAVE`)** — Heavy sword cleave + **Aegis Slam** (radial stun, clears enemy projectiles & grants party Aegis Shield!)
- **RANGER (`DPS / VOLLEY`)** — Fast piercing arrows + **Volley Dash** (invulnerable dash + 5-arrow fan burst!)
- **MAGE (`AOE / BLAST`)** — Homing arcane orbs + **Nova Blast** (52 px explosion that melts monster spawners & shatters secret cracked walls!)
- **CLERIC (`HEAL / SMITE`)** — Radiant mace waves + **Sanctuary** (heals self + Co-Op partner, revives fallen allies & smites undead!)

## Treasure Chests & Class-Specific Gear (32 Unlockables!)
Open Wooden Chests, Locked Gold Vault Chests, and Boss Drops to permanently unlock **4 Weapon Tiers** and **4 Armor Tiers** for every class (16 Weapons + 16 Armors), persisted in the dedicated `crypt` save partition (`0xFA0000`, magic `CRP1`) with automatic NVS fallback.

## 4 Themed Floors + Bosses + Endless Deep Delve
1. **Sunken Crypt** — Boss: *Bone Warden*
2. **Fungal Catacomb** — Boss: *Spore Hydra*
3. **Magma Foundry** — Boss: *Forge Titan*
4. **Lich Citadel** — Boss: *Arch-Lich*

## PC Host Simulator (ASan/UBSan)
```bash
make -C games/dungeon/cryptrush/host test
```

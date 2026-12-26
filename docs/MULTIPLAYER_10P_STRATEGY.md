# ParkLink 10-Player Multi-Transport Strategy (BLE + Local Network + Internet)

This document details the automated **10-player** multiplayer, discovery, IP-to-Park-Code, and cross-game Avatar architecture implemented in **Retro Amusement Park Library OS v2.0.0** (`games/library/`, `games/common/components/cartlib/`, `library/server.py`, and `vercel-vault/api/party.mjs`).

---

## 1. Design Goals & Hardware Constraints

Target hardware: **Waveshare ESP32-S3-Touch-AMOLED-1.75C** (`466×466` round AMOLED rendered at `155×155`, 8 MB octal PSRAM, single shared 2.4 GHz Wi-Fi + BLE 5.0 radio, permanent `1.5 MB` `factory` partition).

Why naive 10-player approaches fail on ESP32-S3:
- **Naive BLE GATT Star**: Maintaining 9 simultaneous BLE GATT connections exhausts NimBLE connection slots, consumes heavy internal RAM, and starves the shared 2.4 GHz radio when Wi-Fi STA is active.
- **Naive Direct IP over Internet**: Two watches on different home Wi-Fi networks or phone hotspots sit behind home NAT / CGNAT, blocking unsolicited inbound UDP/TCP.
- **Naive LAN-Only**: Fails outdoors, on airplanes, or whenever friends are not on the same Wi-Fi router.

---

## 2. The 3-Tier Automated 10-Player Strategy ("ParkLink 10P")

ParkLink merges **up to 10 simultaneous players (`PARK_MAX_PLAYERS = 10`, Slot 0 = Host, Slots 1–9 = Guests)** into a single unified Amusement Park roster across **three automatically escalated/merged transports**:

```
   ┌──────────────────────────────────────────────────────────────┐
   │             UNIFIED 10-PLAYER PARK ROSTER (Slots 0..9)       │
   │   Deterministic Host Election · Deduplicated by 16-bit ID    │
   │   Per-Peer Priority Upgrade: LAN > WAN > BLE > Cloud Relay   │
   └───────────────┬──────────────────┬──────────────────┬────────┘
                   │                  │                  │
         ┌─────────▼─────────┐ ┌──────▼──────────┐ ┌─────▼──────────────┐
         │ TIER 1: BLE 5.0   │ │ TIER 2: LAN UDP │ │ TIER 3: INTERNET   │
         │ Connectionless    │ │ Broadcast +     │ │ IP-Encoded Code +  │
         │ Beacon Mesh       │ │ Star Unicast    │ │ Direct WAN / Cloud │
         │ (Zero Wi-Fi!)     │ │ (UDP :8091)     │ │ Relay (/api/party) │
         └───────────────────┘ └─────────────────┘ └────────────────────┘
```

### Tier 1 — Nearby Bluetooth LE 5.0 Connectionless Presence Mesh (`BLE`)
- **Zero Wi-Fi required, zero GATT connection limit**: Every watch runs NimBLE in **Broadcaster + Passive Observer** mode (`CONFIG_BT_NIMBLE_MAX_CONNECTIONS=0`, `CONFIG_BT_NIMBLE_ROLE_BROADCASTER=y`, `CONFIG_BT_NIMBLE_ROLE_OBSERVER=y`, `CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`, `WIFI_PS_MIN_MODEM`).
- **29-Byte BLE Beacon Payload (`park_ble_encode` / `park_ble_ingest`)** fits inside a single standard legacy BLE advertisement (`<= 31 B`):
  | Offset | Bytes | Field |
  | :--- | :---: | :--- |
  | `0..3` | 4 | Company ID `0xFFFF` + Magic `'P','K'` |
  | `4` | 1 | Protocol v1 + flags (`in_party`, `is_host`, `has_wifi`, `has_lan_ip`, `summoning`) |
  | `5..6` | 2 | Deterministic 16-bit `node_id` (FNV-1a of eFuse MAC) |
  | `7..8` | 2 | 16-bit `room_id` (`0` = open park roamer) |
  | `9..12` | 4 | **25-bit Registered Avatar DNA** + 2-bit `emote` + 5-bit `ride_idx` |
  | `13..14` | 2 | Quantized Park `(x, y)` coordinates (3 px grid covering full `768×704` park) |
  | `15` | 1 | Facing `dir` (2b) + `moving` (1b) + `summon_seq` (5b) |
  | `16..23` | 8 | Uppercase player name |
  | `24..27` | 4 | Local LAN IPv4 (enables **automatic zero-click upgrade to Tier 2 LAN UDP**!) |
  | `28` | 1 | CRC-8 checksum |
- **Scaling to 10+ players**: Because beacons are connectionless broadcasts (~200 ms interval, 20% passive scan duty cycle), 10 watches within ~15–25 m all hear each other simultaneously with **zero connection drops** and minimal radio airtime.
- **Automatic Join UX**: Nearby BLE players immediately walk into your JRPG Amusement Park with a `BLE+N` badge pulsing in the HUD. Tapping **`JOIN +N`** (or tapping their avatar directly in the park) automatically unites everyone into a 10-player party.
- **OTA Coexistence Guard**: During heavy Wi-Fi OTA cartridge flashing, `park_net_esp_set_ota_busy(true)` automatically pauses BLE scan/adv so downloads run at full Wi-Fi speed.

### Tier 2 — Local Network Wi-Fi UDP Auto-Discovery & Star Unicast (`LAN`)
- Whenever Wi-Fi STA connects, ParkLink opens a non-blocking UDP socket on **port `8091`** (`SO_BROADCAST=1`, `SO_REUSEADDR=1`) transmitting compact **48-byte `PL10` packets** (`park_udp_encode` / `park_udp_ingest`).
- **Automatic BLE -> LAN Promotion**:
  - If a nearby watch is heard over BLE AND its advertised `lan_ipv4` shares our `/24` subnet, `park_net_esp.c` automatically registers its IP and switches to direct UDP unicast + LAN broadcast!
  - Even without BLE, any 2–10 watches on the same home/school/office Wi-Fi automatically discover each other via UDP broadcast on `:8091` within 1 second.
- **Router-Safe Unicast**: In addition to `255.255.255.255:8091`, ParkLink unicasts to every discovered peer IP (`s_peer_ips[10]`) so routers with multicast/broadcast throttling still deliver smooth updates to all 10 players.

### Tier 3 — Cross-Network / Internet IP-Based Park Codes & Automatic NAT-Safe Relay (`WAN` + `NET`)
To let up to **10 devices on completely different networks** join each other effortlessly:

1. **Deterministic IP-to-Park-Code Codec (`cart_parkcode.h` / `cart_parkcode.c`)**:
   - Encodes a **32-bit IPv4 address + 3-bit mode/port offset + 5-bit CRC-5 = 40 bits** into an **8-character Crockford Base32 code (`XXXX-XXXX`)** (unambiguous alphabet `0-9 A-H J K M N P-T V-Z`; auto-maps `O->0`, `I/L->1`).
   - **100% Single-Character Typo Detection**: The 5-bit CRC-5 (`x^5 + x^2 + 1`) spans the full symbol width of Base32, mathematically guaranteeing that any single-character typo at any of the 8 positions is immediately rejected on-device before hitting the network.
   - **Automatic Public IP Discovery (Built-in STUN)**: As soon as a watch joins Wi-Fi, `park_net_esp.c` sends a lightweight `{"action":"whoami"}` call to `POST <server_url>/api/party` (`library/server.py` or `vercel-vault/api/party.mjs`), which echoes back the watch's real Public IPv4 (`public_ip`). The watch automatically generates its `XXXX-XXXX` Park Code from that Public IP (falling back to its LAN IP if local-only, or a BLE seed if offline).
2. **Automatic Dual-Path Cross-Network Join**:
   When Players 2–10 enter the host's 8-character Park Code on the single-screen 32-key Crockford Base32 keypad (`MODE_CODE_KEYB`):
   - **Step A (Instant Local Decode)**: Decodes `(target_ipv4, target_port, room_id)` right on the watch and immediately verifies the CRC-5 checksum.
   - **Step B (Direct UDP Probe — `LAN` / `WAN`)**: Sends direct UDP `PL10` packets to `target_ipv4:target_port`. If the devices share a LAN, VPN, or port-forwarded WAN IP, peer-to-peer UDP links directly in `< 50 ms`.
   - **Step C (Automatic NAT-Traversal Cloud Relay — `NET`)**: In parallel, both Host and Guests sync compact JSON snapshots through `POST <server_url>/api/party` keyed by that exact `XXXX-XXXX` code. Because both sides make outbound HTTPS/HTTP requests, watches on completely different home routers, café Wi-Fi, or cellular hotspots join the exact same 10-player park with **zero router setup or port forwarding**.
3. **Hybrid Mixed-Transport 10-Player Park**:
   Because all three tiers feed into the same `park_link_t` roster (`upsert_peer` deduplicated by `node_id`), a single 10-player session can mix **3 nearby BLE friends + 4 same-Wi-Fi friends + 3 remote Internet friends via Park Code = 10 simultaneous players** in one park!

---

## 3. Deterministic 10-Player Slot Assignment & Game Cartridge Handoff

- Every watch sorts the active party's `node_id`s identically (putting the `is_host` node in Slot `0` and sorting guests `1..9` by `node_id`), so all 10 watches agree on player indices `0..9` without a single extra handshake round-trip.
- When launching any game ride (`MODE_CONFIRM` -> Play / Install), Library OS persists:
  1. The player's **Registered Cross-Game Avatar** (`cartlib_set_avatar` -> NVS `cartlib/avatar_v1`), readable by every game via `cartlib_get_avatar()` and renderable via `cart_avatar_raster()` / `cart_av_token_rgb565()`.
  2. The active **10-Player Party Handoff** (`cartlib_set_party_handoff` -> NVS `cartlib/party_v1`), passing the room code, transport tier, host IP/port, local slot `0..9`, and all 10 party members' names and 32-bit Avatar DNA directly to the booted game cartridge!

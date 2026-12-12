# Ring Road: research and plan

A top-down open-city driving game for the round 1.75" AMOLED board, in the genre of the early
top-down crime games (GTA 1, GTA London, GTA 2): steal any car, take jobs, the police come after
you, shake them off, get paid. **It is an original game.** It borrows genre mechanics only: no
names, characters, art, logos, music, map, catch-phrases ("wasted", "busted") or mission scripts
from those games. The city, its districts, the cars, the jobs and every line are our own.

"Ring Road" is the loop road around the island city, and the ring of light at the edge of the
round screen, the game's radar. No notable game uses the name (checked on MobyGames, Steam and
itch.io; only a student project and one level of another game use the phrase).

## 1. What the research says

### What makes the genre feel the way it does

| Mechanic in the old games | Keep? | Ring Road version |
|---|---|---|
| A **wanted level** that rises with crimes the police see. In GTA 2 each step brings a worse response: one car, then chasing cars, roadblocks, armoured vans... ([gta.wiki, GTA 2 wanted level](https://gta.wiki/wiki/Wanted_Level_in_GTA_2)) | Yes | **Heat 0–5**, five siren pips at the top that flash while a cop can see you |
| Lose it at a **respray shop**, a bribe, or by finishing a mission; low levels fade if you hide ([gta.wiki, GTA 1 wanted level](https://gta.wiki/w/Wanted_Level_in_GTA_(1997_game))) | Yes | Low heat fades when no cop has seen you for a while; high heat only clears at a **paint shop** or when a job ends |
| Jobs come from **ringing payphones**; an arrow points to the target ([gta.wiki, GTA 1](https://gta.wiki/w/Grand_Theft_Auto_(1997_game))) | Mechanic yes, look no | **Job beacons**: pulsing markers on the pavement that chirp as you get near; the target pointer sits on the screen's rim |
| Points × a **multiplier** that grows with each finished job; a points target ends the city; arrest halves the multiplier ([Wikipedia](https://en.wikipedia.org/wiki/Grand_Theft_Auto_(video_game))) | Yes | Cash × **x1–x5**; reach **$50,000** and the city is yours; caught halves the multiplier |
| GTA 2's **respect**: easy, medium and hard phones ([Grand Theft Wiki](https://www.grandtheftwiki.com/Respect)) | Simplified | Beacons come in **green, yellow and red**; yellow opens at x2, red at x4 |
| Car-jacking, many car types, pedestrians who dive aside | Yes | 7 models (compact, sedan, taxi, sports, van, truck, police); pedestrians dive and get back up |
| A straight-down camera that rises with speed. The common complaint is that **you cannot see far enough ahead** ([Shamus Young](https://www.shamusyoung.com/twentysidedtale/?p=43083)) | Yes, fixed | The camera **leads the car** by 0.4 s of travel (at most 45 px) and pulls back a little with speed |
| **Extruded buildings** whose roofs lean away from the screen centre | Yes | The same projection on a round screen: towers lean outward toward the rim |
| On-foot gunplay, weapons, gang wars, the army, radio, trains, multi-level roads | **No** | The screen is too small to aim on, and the game is about driving. Knocked-down pedestrians get back up |

### Car handling

- [iforce2d's top-down car](https://phaser.io/tutorials/box2d-tutorials/top-down-car-physics) cancels each tyre's sideways velocity, capped so the car can skid. The size of the cap sets the road feel, from dry to wet to a speedboat.
- [carphysics2d](https://raw.githubusercontent.com/spacejack/carphysics2d/master/public/js/Car.js), a port of Marco Monster's model, does the same with a handbrake that cuts rear grip. It eases the steering lock back at speed.
- [Marco Monster's notes](https://rsms.me/etc/car-physics/) give the low-speed rule: yaw rate = v · tan(δ) / wheelbase.

Ring Road uses a kinematic "bicycle" car with exponential sideways grip:

- **Sideways speed:** v_lat ×= e^(−g·dt). Normal grip g ≈ 15/s; with the handbrake (BOOT held) g ≈ 2/s, which gives the drift.
- **Steering lock:** δmax = 38° / (1 + v/40), so the car is quick at low speed and calm at high speed.
- **Turning:** yaw rate = v · tan(δ) / wheelbase, with sideways acceleration capped at about 250 px/s² so hard turns skid.

### AI

- **Traffic** works the way it does in Midtown Madness ([Game Developer](https://www.gamedeveloper.com/programming/ai-madness-using-ai-to-bring-open-city-racing-to-life)):
  - Each car follows the lane direction stored in its road tile (GTA 2's editor stored "arrows" per tile).
  - It watches only the car ahead in its lane.
  - At a junction it picks straight 50%, left 25% or right 25%.
  - A pool of 12 cars lives in a bubble around the player. They spawn just outside the view and despawn further out.
- **Police** drive down a breadth-first-search distance field ([Red Blob Games](https://www.redblobgames.com/pathfinding/tower-defense/index.html)):
  - One BFS from the player's tile, redone when the player changes tile, steers every cop.
  - Close up, they use pursuit steering: they aim at where you will be ([Envato Tuts+](https://code.tutsplus.com/understanding-steering-behaviors-pursuit-and-evade--gamedev-2946t)).
  - Roadblocks and box-ins follow Need for Speed's escalation ([police action levels](https://cheatingdome.com/pc/needforspeedmostwanted_policeactionlevels.htm)).
- **Pedestrians** compare their sideways distance to a car's path with half the car's width, and dive the other way.

### Buildings

A point at height h, seen from a camera at height H above the screen centre c, is drawn at
c + (p − c) · H / (H − h). The roof is the footprint, scaled about the screen centre. The walls fill
the space between footprint and roof. Draw order:

1. ground;
2. markers, pedestrians and cars;
3. trees;
4. buildings, lowest first; for equal heights, the one furthest from the centre first.

([gamedev.net thread](https://www.gamedev.net/forums/topic/589127-gta-style-buildings-without-3d-acceleration/))

### The round screen

- A round screen has about 22% less room than a square one ([Wear OS guidelines](https://developer.android.com/design/ui/wear/guides/get-started/design-for-wearables)). The biggest square inside our 155 px circle is 110 px.
- Watch-game lessons ([Mineshaft postmortem](https://gamedeveloper.com/design/playing-with-wearables-a-journey-in-ultra-small-game-design)):
  - Accept touches anywhere on the screen.
  - Put indicators in the world and at the edge, not in corners.
  - Use hard-edged pixel art.
  - Keep sessions short.
- Touch controls should keep the finger off the action: **steer toward where you touch, measured from the centre**, so the thumb rests near the rim.
- Tilt control needs:
  - a neutral angle taken when play starts;
  - full lock at about 25°, with a 3° dead zone;
  - light smoothing ([Unity forum](https://discussions.unity.com/t/input-acceleration-calibration/575554), [Game Developer](https://www.gamedeveloper.com/programming/using-the-accelerometer-in-games-part-2)).
- Gyro steering (added later, on request) treats the board as a steering wheel:
  - the turn rate about the screen's normal is integrated for a quick response;
  - while the board is held up, gravity's angle in the screen's plane pulls the estimate back, so it does not drift (a complementary filter);
  - held flat, the gyro works alone and eases back to the middle;
  - the gyro's resting bias is learnt whenever the board is still;
  - its sign is checked against gravity's angle as the board turns, and flipped if they keep disagreeing;
  - full lock at about 35°, with a 3° dead zone. A finger on the top half is the gas, the bottom half the brake.

### Procedural city

- Grid roads, districts by nearest seed, a river with bridges only on some roads, and one paint shop per area. This follows [Rudzicz's iterated subdivision](https://www.sable.mcgill.ca/~clump/papers/rudzicz-08-iterated.pdf) and [nullpointer's city maps](https://www.nullpointer.co.uk/generating-city-maps.html).
- The map is made on the device from a fixed seed. No map file is needed, and every board gets the same city.

## 2. The game

**Goal.** Earn $50,000 to own the city.

**Jobs.** Five kinds, from beacons:

| Job | What you do | Pay (× multiplier) |
|---|---|---|
| Courier | Take a parcel to a place across town before the timer runs out | $400–900 |
| Race | Hit six checkpoints in time | $1,200 |
| Boost | Steal the car the client names, bring it to the garage; pay scales with its damage | up to $2,000 |
| Takedown | Ram a fleeing van until it is wrecked | $2,500 |
| Getaway | Pick the crew up at the bank (heat jumps to 3), then reach the garage | $3,000 |

**Multiplier.** Each finished job adds one, up to x5. Getting caught halves it. Getting wrecked costs a tenth of your cash.

**Heat.** Crimes only count if a cop sees them, except jobs that set heat directly.

| Crime | Heat |
|---|---|
| Jacking a car | at least 1 |
| Jacking a police car | at least 2 |
| Knocking someone down | +1, minor crimes cap at 2 |
| Ramming a cop | +1, caps at 4 |
| Wrecking a cop | +1 |

| Heat | Police response | Clears |
|---|---|---|
| 1 | one car comes to look | 10 s unseen |
| 2 | two cars that ram | 20 s unseen |
| 3 | three cars and roadblocks across the road ahead | 40 s unseen, paint shop, or a job's end |
| 4 | four cars; pairs that get ahead of you and brake | paint shop or a job's end |
| 5 | five cars, some faster than you | paint shop or a job's end |

**Caught.** Stopped with a cop car touching you for 2 s, or a cop car beside you while on foot.

**Wrecked.** A car on fire explodes after 3 s, so get out.

**Places.**

| Place | Use |
|---|---|
| Garage | Your hideout; deliveries end here |
| Bank | The getaway pick-up |
| Precinct | You walk out of it when caught |
| Clinic | You walk out of it when wrecked |
| Three paint shops | Drive on the pad: $250 per heat level, new colour, heat 0 |
| Six job beacons | Where jobs start |

**Districts.** Each district has its own buildings:

- **Downtown:** glass towers.
- **Old Town:** brick mid-rises.
- **Docks:** warehouses, containers and piers.
- **Suburbs:** houses and gardens.
- **Central Park:** grass, trees and a pond.

A river crosses the island, and only some roads have bridges.

## 3. Controls

| Input | On foot | In a car |
|---|---|---|
| Touch and hold | walk toward the finger (distance from the centre = speed) | drive toward the finger: the car turns and accelerates; behind you = brake, then reverse |
| Finger at the centre | stop | brake |
| Let go | stop | roll to a stop |
| BOOT tap | get into the nearest car (the driver is thrown out) | get out |
| BOOT hold | run | handbrake: slide round corners |
| PWR tap | the menu: resume, map, help (8 pages), settings, quit job; PWR again resumes | same |
| PWR hold | save and go dark | same |
| Tilt (setting, on or off) | lean the board the way you want to go; neutral set when you leave the menu | same |
| Gyro (setting, on or off) | (the finger steers) | turn the board like a wheel; top half of the screen = gas, bottom half = brake, then reverse |

Nothing may leave the player stuck:
- trees are rough ground (slow, high drag), not walls;
- a car pressed against a wall or a car (not the job's target) for 3 s without moving 24 px hops to the nearest free lane;
- on foot, being inside something solid moves you to the nearest open tile;
- police right next to you catch you first.

## 4. Screen

- **World:** inside a 72 px circle. 155 × 155 logical pixels, 8-bit palette, 3× on the 466 px panel.
  - A road lane is a 16 px tile.
  - A car is about 14 × 7 px.
  - The view is 9 tiles across at rest. It zooms out to 0.8× at top speed, and the camera leads the car.
- **Rim ring (r 73–76): the radar.**
  - Yellow: the target.
  - Green: the nearest beacon, when you are free.
  - Flashing red and blue: each cop within 400 px.
  - Purple: the nearest paint shop, while you have heat.
- **Top:** five siren pips (heat), cash and the multiplier.
- **Bottom:** the job timer or instruction, and the car's damage bar.
- **Banners:** a short line in the middle ("COURIER: TO THE DOCKS", "+$800", "CAUGHT", "WRECKED"). SAM says it aloud.
- **Menu:** slides down over the city. One column of buttons, the same layout on every page, big enough for a thumb.
- **Map** (in the menu): the whole island at 1 px per tile, which fills the round screen. It shows you, the target, beacons, paint shops and the garage.
- **Help** (in the menu): eight pages of at most seven 19-character lines, with page dots. The fixer reads each one out.

## 5. Sound

- **Synthesised at 16 kHz:**
  - engine: a pulse wave whose pitch follows speed;
  - two-tone siren: louder as the nearest chasing cop gets closer;
  - tyre skid: filtered noise;
  - crash, horn, cash, job start and end, explosion and paint shop sounds.
- **Voice:** SAM speaks job briefings and police news. It is the same offline voice as Chomp.

## 6. How it is built

The structure follows Chomp, so the same tools and habits apply:

| Layer | Files | Runs on |
|---|---|---|
| Game (portable C, no ESP-IDF) | `game.c` (states, player, heat, jobs, score), `city.c` (generator, tile queries), `cars.c` (physics, traffic, police, pedestrians), `draw.c` + `gfx.c` (renderer, HUD, palette) | board and PC |
| Platform | `plat.h`; `plat_esp.c` on the board, `host/plat_host.c` on the PC | |
| Board | `screen.c` (band renderer + dirty tiles + DMA, from Chomp's `ui.c`), `input.c` (touch, buttons, IMU tilt), `audio.c` (synth mixer + SAM), `store.c` (save log), `console.c` (test commands, `shot`) | board |
| Shared | `games/common/components/board`, `pix8`, `sam` | both games |
| Simulator | `host/`: scenario scripts drive the game and write PNG frames | PC |

**Budget (measured on the board).**

- **Map:** 128 × 128 tiles: tile type, road info and building id, 64 KB in internal RAM; 218 buildings generated (room for 1,400).
- **Pools:** 30 cars, 26 pedestrians, 32 effects.
- **Frame time while driving:** about 11.5 ms of CPU, so 58 fps against a 60 fps cap:
  - drawing about 7.7 ms: ground 4 ms, sprites 2 ms, buildings 1 ms, HUD and rim under 1 ms;
  - pixel expansion and queueing the changed tiles about 3 ms;
  - the game step under 1 ms;
  - the QSPI bus is never what the frame waits for (under 0.1 ms of waiting).
- **Title screen:** 51 fps; the drifting camera changes about 40% of the screen each frame.
- **Memory:** about 88 KB of internal RAM free after start; the app is 431 KB.
- **No speech recognition:** no ESP-SR and no model partition, so the app is small and boots in about 2 s.

**Flash and the other game.**

- **Partition table:** the same 16 MB layout as Chomp's, so both saves survive switching.
  - The app is at 0x10000 (1 MB), where Chomp's is.
  - The city save is a 64 KB `city` partition at 0xFF0000. That is the last 64 KB of Chomp's `audio` partition, which Chomp reserves but never writes. If Chomp ever stores sound clips there, they must stop short of 0xFF0000.
  - Chomp's `pet` save (0x3C0000) and speech model (0x110000) are not touched.
- **Switching:** flashing either game leaves the other game's save in place. Flash Ring Road with `idf.py flash`. Flash Chomp back with `idf.py flash` from its folder, which rewrites its partition table and model.

## 7. Build order

1. Move Chomp into `games/virtual-pet/chomp`, and share the board, SAM and pixel helpers. ✔
2. City generator, ground renderer and extruded buildings in the simulator (PNG). ✔
3. Player on foot and in cars, car physics, collisions, camera. ✔
4. Traffic, pedestrians, police and heat, the rim radar. ✔
5. Jobs, cash and multiplier, places, banners, pause map, title. ✔
6. Board: screen, input, audio, console, save. Flash, measure fps, tune. ✔
7. README, simulator scenarios, commit. ✔
8. The menu on PWR with help and settings, gyro steering, nothing that can leave you stuck. ✔
9. Bluetooth LE multiplayer (`mp.c`, `ble_mp.c`): NimBLE dual-role Host (Peripheral) / Guest (Central) with 20-byte packets over a custom 128-bit GATT service (no NVS partition needed, host buffers in PSRAM, pinned to Core 0 so Core 1 stays at 60 fps). Supports Free Roam (cruise, bump, honk, Meet Up), VS Race (6-checkpoint synced street race with 3-2-1-GO grid start), and Crown Tag (60 s ram-to-steal chase). ✔

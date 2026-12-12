# Ring Road

A top-down open-city driving game for the round Waveshare ESP32-S3-Touch-AMOLED-1.75C. Steal a car, run jobs for cash, and keep the police off you, on an island city of 128 × 128 tiles that is generated on the board.

It is an original game in a familiar genre: its own city, rules, art, text and sounds. The research and the full rules are in [DESIGN.md](DESIGN.md).

![Title, a courier job, driving, getting paid, a police chase, the menu, a help page, the paint shop](docs/screens.png)

## How to play

**Goal:** earn $50,000. The pay for every job is multiplied by your multiplier: x1 at the start, +1 for each job done, up to x5.

### Controls

| Input | On foot | In a car |
|---|---|---|
| Finger on the screen | Walk toward it; further from the centre is faster | Drive toward it; further out is more throttle |
| Finger in the middle | Stand still | Brake, then reverse |
| BOOT, tap | Take the nearest car (the driver gets thrown out) | Get out (below walking pace) |
| BOOT, hold | Run | Handbrake: slide round corners |
| PWR, tap | The menu: help, settings, the map, quit the job. Tap again to play | |
| PWR, hold 1.5 s | Save and go dark; touch the screen to come back | |

### The menu

Press PWR once and the menu slides down over the city; press it again, or tap RESUME, to carry on. BOOT goes back a step.

- **Map:** the whole city, with the places, the police and your target.
- **Help:** how to play, in nine pages (including Bluetooth multiplayer). Tap the right side (or swipe left, or press BOOT) for the next page and the left side for the one before. The fixer reads each page out unless the sound is off.
- **Settings** (kept in the save):
  - **Gyro steer, on or off:** hold the board up and turn it like a steering wheel; turn it left and the car turns left. A finger on the top half of the screen is the gas, and on the bottom half the brake, then reverse. On foot the finger steers as usual.
  - **Tilt steer, on or off:** tip the board the way you want to go.
  - Only one of the two can be on. With both off, a finger steers.
  - **Sound:** loud, quiet or mute.
  - **Set level:** the way you hold the board now counts as straight. This also happens whenever you leave the menu.
  - With gyro or tilt on, a slider shows it live, so you can try it before driving.
- **Bluetooth:** two-board Bluetooth LE multiplayer (no Wi-Fi or router needed):
  - **Auto-detect is on by default:** bring two Ring Road boards near each other and they automatically discover each other, negotiate Host/Guest by BLE MAC address, and link with zero menu taps! (Also works seamlessly with manual **HOST** / **JOIN** and can be toggled **OFF** anytime in `PWR` → `BLUETOOTH`.)
  - Once linked, both boards see each other in the shared city with a cyan **P2** tag, cyan rim radar marker, and cyan dot on the map.
  - **Modes:** **Free Roam** (cruise, bump, tap BOOT while moving fast to honk), **VS Race** (6-checkpoint street race with 3-2-1-GO grid start, +$1,500 winner prize), and **Crown Tag** (60 s chase: hold the flashing gold crown to score, ram to steal it, +$1,500 prize).
  - **Meet Up** warps you onto a clear road lane beside P2.
- **Quit job:** during a job.

### If you get stuck

- **Against a wall or wedged between cars:** keep pressing. After about 3 seconds without getting anywhere, the car hops back onto the nearest free road. Pushing a job's target car does not count.
- **Parks:** trees are rough ground, not walls, so you can drive through slowly.
- **On foot:** if you end up inside something solid, you step out to the nearest open spot.
- **Police right next to you:** being caught comes first.

### The screen

- **Top:** heat stars, your cash and the multiplier.
- **Middle:** job banners.
- **Bottom:** the job timer, what to do next, and the car's damage bar.
- **Rim, the radar round the edge:**
  - **Yellow** (three segments): where the job wants you.
  - **Green, yellow or red:** the nearest beacon that gives you a job.
  - **Flashing red and blue:** police cars.
  - **Purple:** the nearest paint shop, while you have heat.
  - **Cyan** (three segments): player 2 in Bluetooth multiplayer (flashes **gold** when P2 holds the Crown).
  - **White ring filling up:** you are about to be caught.

### Jobs

Drive onto a beacon pad to start one.
- **Green beacons** work from the start.
- **Yellow beacons** need x2, and **red beacons** need x4. They pay more and are harder.

| Job | What to do |
|---|---|
| Courier | Get to a district before the clock runs out |
| Race | Drive through the checkpoints in order, in time |
| Boost | Find the named car, bump it to a stop, take it, and bring it to the garage. Damage cuts the pay |
| Takedown | Ram the purple target until it burns, before it gets away |
| Getaway | Pick the crew up at the bank. The alarm brings heat; get them to the garage |

### Heat

Crimes raise your heat from 1 to 5: jacking a car (worse if it's a police car), hitting people, ramming or wrecking police.

| Heat | Police response | How it clears |
|---|---|---|
| 1–3 | 1, 2, then 3 cars chase. Roadblocks start at 3 | Stay out of sight for 10, 20 or 40 seconds |
| 4–5 | Riot vans join. At 5 every cop is faster | Finish a job, or pay a paint shop $250 per heat level |

- **Caught:** a cop within reach while you are stopped, for 2 s in a car or 1 s on foot. Your multiplier is halved and you walk out of the precinct.
- **Wrecked:** your car burns. The clinic keeps 10% of your cash.

Progress is saved automatically every minute, after every job, and when you hold PWR.

## Build and flash

```sh
cd ~/Code/esp32-s3 && . sdk/esp-idf/export.sh
cd games/open-world/ringroad && idf.py build
idf.py -p /dev/ttyACM0 flash
```

- **Backup first:** before the first flash, make sure the factory backup exists (see the top-level README).
- **Switching with Chomp:** both games use the same 16 MB partition layout, and each save has its own place, so either game can be flashed over the other without losing a save.
  - Ring Road's save is the 64 KB `city` partition at 0xFF0000. That is the last 64 KB of Chomp's reserved, unused `audio` area.
  - Flashing Ring Road doesn't touch Chomp's `pet` save or its speech model.
  - To go back to Chomp, run `idf.py flash` in `games/virtual-pet/chomp`.

## The PC simulator

The game layer (`main/game.c cars.c city.c draw.c gfx.c`) is portable C. The simulator in `host/` runs it against scripted scenarios and writes PNG frames, built with AddressSanitizer and UBSan.

```sh
cd games/open-world/ringroad/host
./run.sh scen/*.txt          # every scenario, fresh save each; logs and frames in out/
make && ./out/mapview out/map.png   # the whole city, 4 px per tile
```

| Scenario | Checks |
|---|---|
| `00_screens` | The picture at the top of this README (the test cheat is switched off for each snapshot) |
| `01_start` | Title, start, getting into the car outside the garage, driving |
| `03_heat` | Police arrive, a stopped car is caught (multiplier halved), a chase with roadblocks |
| `05_pause_save` | The paint shop, the menu's settings, holding PWR, a power cycle keeps the save and the settings |
| `06_menu_help` | The menu: PWR opens and closes it, help pages by tap, swipe and BOOT, the map, the steering toggles, quit job, the menu from the title |
| `07_gyro` | Gyro steering: left turns left, gas and brake by halves of the screen, set level, a quick turn followed at once, a gyro wired the other way round is noticed |
| `08_unstuck` | A car pushed into a wall hops back onto the road, driving through trees, stepping out of a building |
| `11`–`15` | Each job, start to finish, played by the simulator's autopilot |
| `16_multiplayer` | Bluetooth menu, Host/Join, P2 rendering/map/honk/bump, VS Race 6-checkpoint win, Crown Tag steal & timer, Guest sync, disconnect |

**Script commands:**

- **Input:** `wait`, `tap`, `hold`, `down`, `move`, `up`, `drive DEG S`, `boot`, `boothold`, `pwr`, `pwrhold`, `tilt GX GY`, `wheel DEG [S]` (turn the board like a wheel, + is left), `gyroflip` (a gyro that reads the other way round).
- **Driving:** `auto S` drives toward the job target along the roads. `autojob S` plays the whole job: it takes cars, nudges boost cars to a stop, rams takedown targets and stops at goals.
- **Set-up:** `set FIELD V`, `warp TX TY`, `warpto PLACE`, `seed N`, `reload` (a power cycle).
- **Checks:** `expect FIELD OP V`, and `waituntil FIELD OP V MAXS`, which waits for a condition instead of guessing a time. `mark` remembers the heading, and the field `turned` is the degrees since. The fields are listed at the top of `host/sim.c`.
- **Frames:** `snap`, `sheet`, `png`.

`RR_STATUS_EVERY=2 ./rr-sim ...` prints the status line every 2 simulated seconds.

The job scenarios were also swept over 8 random seeds each, and all 40 runs pass. Before the stuck rescue, 5 of them stalled with the autopilot boxed in by police: the test cheat (`set god 1`) switches off being caught, which in a real game would have ended it.

While the test cheat is on, the board shows TEST at the bottom of the screen and TEST MODE ON in the menu. It is never saved: a restart clears it.

## The serial console

With the board on USB, `tools/serial_log.py` and `tools/shot.py` (in the repo root) drive it:

```sh
python3 tools/serial_log.py 20 --cmd '3:tap 77 77' --cmd '5:boot' --cmd '6:drive 0 3000' --cmd '10:status'
python3 tools/shot.py out.png --sheet --at 4,8 --cmd '3:tap 77 77' --cmd '5:set heat 3'
```

**Console commands:**

- **Game:** `status`, `set cash|mult|heat|job|steer|sound|car|wipe|god V`, `warp TX TY`, and `wipe` (erases the save and restarts).
- **Input:** `tap`, `hold`, `down`, `move`, `up`, `drive DEG MS [MAG]`, `boot`, `boothold MS`, `pwr`, `pwrhold`.
- **Screen:** `shot`, `fps`, `prof` (drawing time by layer since the last `prof`), `bright`, `pause`.
- **Hardware:** `stacks`, `imu` (accelerometer, gyroscope, its learnt bias, and the wheel angle), `touch`, `pmu`.
- **Sound:** `sfx N`, `say TEXT`.

## How it works

| File | What it does |
|---|---|
| `main/city.c` | The island, the river and bridges, roads with lane arrows, districts, blocks of buildings, docks, park, beaches, and the 13 places |
| `main/cars.c` | Car physics (a bicycle model with grip and handbrake), collisions, damage, traffic on the lanes, pedestrians, police: a flow field toward you, pursuit, roadblocks |
| `main/game.c` | The player, heat, being caught or wrecked, jobs, cash, the camera, the menu, the gyro wheel, the stuck rescue, save, events |
| `main/help.c` | The eight help pages: the text on screen and what the fixer says |
| `main/draw.c` | Ground drawn by sampling the tile map per pixel; cars, people and effects; buildings extruded toward the camera with windows per floor; the HUD, rim radar, title, menu, help, settings and map |
| `main/gfx.c` | The palette, 155 × 155 logical pixels drawn in bands of 8 rows, primitives, text |
| `main/screen.c` | Each band's 8 × 8 tiles are hashed; only the changed ones are enlarged 3× and sent to the panel |
| `main/input.c` | Touch (CST9217), BOOT and PWR, tilt and turn rate (QMI8658 accelerometer and gyroscope, whose resting bias is learnt while the board is still) |
| `main/audio.c` | One mixer: an engine that follows revs and throttle, a siren wail, skid noise, 16 effects, and the fixer's voice (SAM) |
| `main/store.c` | The save: a log of 512-byte slots in the `city` partition, safe if the power is cut mid-write |

**Measured on the board while driving:**

- **Frame rate:** 58 fps (capped at 60), using 11.5 ms of CPU per frame.
- **Drawing (7.7 ms):** ground 4 ms, sprites 2 ms, buildings 1 ms.
- **Enlarging and sending the changed tiles:** about 3 ms. The display bus is never the bottleneck.
- **Game step:** under 1 ms.
- **App and memory:** the app is 431 KB, with about 88 KB of internal RAM free.

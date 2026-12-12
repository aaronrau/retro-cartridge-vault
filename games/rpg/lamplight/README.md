# Lamplight

A fantasy role-playing game in the Japanese style for the round Waveshare ESP32-S3-Touch-AMOLED-1.75C. Three heroes cross an overworld, rest at inns, buy gear, explore four dungeons and fight in active-time battles with elemental magic, to relight three Great Lamps and face the Hollow King.

It is an original game in a familiar genre. It borrows the genre's machinery from Final Fantasy, Ultima and Dragon Quest: the overworld, the party, ATB gauges, elemental weaknesses and the friendly inn. The world, story, heroes, monsters, spells, art and music are all its own. The research behind it and the full rules are in [DESIGN.md](DESIGN.md).

![Title, the story, the overworld, a shop, a battle, the spell list, the menu, a dungeon spring, the floor map, the Hollow King, the ending](docs/screens.png)

## How to play

**Goal:** the Hollow King has snuffed out the three Great Lamps, and the Dusk, a fog full of monsters, is creeping over the Vale. Relight the Leaf Lamp in Moss Grotto, the Tide Lamp in the Tide Caves and the Flame Lamp on Cinder Peak, then climb the Hollow Spire. Each lamp you light burns away a wall of Dusk and opens the next part of the map. The gold marker on the rim always points to where to go next.

### Controls

| Input | Walking | In a battle | Text and menus |
|---|---|---|---|
| Finger held on the screen | Walk toward it | — | — |
| Tap | — | Pick a command, a spell or a target | Next line / press a button |
| BOOT, tap | — | Quick FIGHT on the first foe (or confirm a target, or back out of a list) | Next line / back |
| BOOT, hold | Run (double speed) | Hold 0.6 s: AUTO on or off | — |
| PWR, tap | The menu | The menu | Close the menu |
| PWR, hold | Save and go dark; touch the screen to come back | | |

### The party

| Hero | Class | Good at | Magic and skills (level learnt) |
|---|---|---|---|
| BRAM | Knight | HP, attack, defence | CLEAVE 4 (all foes), SUNDER 9 (ignores defence), RALLY 14 (party attack up) |
| SABLE | Mage | Magic, MP | SPARK 1 (fire), FROST 3 (ice), BOLT 5, BLAZE 9, HAIL 12, STORM 15 (fire, ice and bolt on all foes), NOVA 20 |
| WREN | Cleric | Speed, healing | MEND 1, CLEANSE 4 (poison), LIGHT 6 (holy), HYMN 10 (heal all), REKINDLE 13 (revive), AEGIS 17 (party defence up) |

### Battles

- **The gauges:** everyone has a gauge that fills with time; faster fighters fill theirs sooner. When a hero's gauge is full, their commands open: **FIGHT, MAGIC** (SKILL for Bram), **ITEM, GUARD, RUN, AUTO**.
- **Wait or Active:** in Wait mode (the default) time stops while you choose. In Active mode it keeps running.
- **Targets:** tap a foe, or a hero for healing. With only one choice it is picked for you.
- **Elements:** most monsters are weak to one of fire, ice, bolt or holy (half as much again) and some shrug one off (half damage). The help pages and the town talk give hints.
- **AUTO:** the party fights by itself: healing when someone is low, reviving the fallen, using magic on weaknesses. Tap the screen to take over again.
- **Guardians:** each lamp has a keeper, and you can't run from them. The last floor of every dungeon has a **spring** next to the stairs: walk into it to heal fully and save before the fight.
- **Falling:** if all three fall, you wake at the last inn you used, with half your gold. Nothing else is lost.

### Towns, dungeons and the menu

- **Towns** (Hearth, Brinewick, Emberford): walk onto one for INN (heal and save), SHOP (a better weapon and armour for each hero, plus items), TALK (hints that change as you light lamps) and LEAVE.
- **Items:** TONIC heals 60 HP, MANA DEW gives 25 MP, EMBER FEATHER revives a fallen hero, ANTIDOTE cures poison.
- **Dungeons:** find the stairs down, and walk into chests to open them; the deepest chests hold each hero's best gear. On the last floor, walk into the cold lamp to wake its keeper.
- **The menu** (PWR): RESUME, PARTY (stats and gear), ITEMS, MAGIC (heal outside battle), MAP (the overworld, or the floor you are on), HELP (nine pages, read aloud), SETTINGS, SAVE, and **BLUETOOTH** (tap the bottom `BLE` bar or open it in SETTINGS).
- **Bluetooth 2-Player Co-op:** two boards automatically find and link each other (**AUTO LINK** on by default, or pick **HOST GAME** / **JOIN GAME** / **TURN OFF** in `BLUETOOTH`).
  - See player 2 walking live across the Vale and dungeons with a teal **P2** marker on the field, rim radar, and map.
  - **WARP TO P2** teleports straight to your friend's map and dungeon floor; **SEND TONIC** gifts a Tonic & heals them; **BOOT** on the field sends a golden lamp-flare wave.
  - **Co-op Battles & Boss Raids:** tap **JOIN FIGHT** when P2 is fighting to raid the same monsters/boss together — every hero strike, spell, or heal sends live **Co-op Assist Strikes** and **Blessing Heals** across Bluetooth to your partner's battle! Relighting a Great Lamp showers your partner with +100G and a full heal.
- **Settings:** SOUND loud, quiet or off; BATTLE wait or active; FIGHTS normal or fewer (random battles half as often).
- **Saving:** at an inn, at a spring, from the menu, on PWR hold, and by itself every 90 seconds of walking.

## Build and flash

```sh
cd ~/Code/esp32-s3 && . sdk/esp-idf/export.sh
cd games/rpg/lamplight && idf.py build
idf.py -p /dev/ttyACM0 flash
```

- **Backup first:** before the first flash, make sure the factory backup exists (see the top-level README).
- **Switching games:** Lamplight uses the same 16 MB partition layout as Chomp and Ring Road, and keeps its save in its own place, so the games can be flashed over each other without losing a save.
  - Lamplight's save is the 64 KB `lamp` partition at 0xFE0000, just below Ring Road's `city` save at 0xFF0000. Both sit in the unused tail of Chomp's `audio` area.
- **On the board:** 30–32 fps; 1–3.6 ms of CPU per frame; the app is 0.45 MB.
- **The console** (USB serial, as in Ring Road): `status`, `set <field> <value>`, `tap x y`, `boot`, `pwr`, `shot`, `fps` and more.
  - The `set` fields: gold, level, lamps, map, heal, sound, enc, battle, wipe, god, items, auto, gear.
  - `tools/shot.py` takes screenshots, and `tools/serial_log.py` sends commands on a timeline.

## The PC simulator

The game (`main/game.c battle.c world.c data.c art.c draw.c music.c help.c gfx.c`) is portable C. The simulator in `host/` runs it against scripted scenarios and writes PNG frames, built with AddressSanitizer and UBSan. It can also write the music to a WAV.

```sh
cd games/rpg/lamplight/host
./run.sh scen/*.txt          # every scenario, a fresh save each; logs and frames in out/
```

| Scenario | Checks |
|---|---|
| `00_screens` | The picture at the top of this README |
| `01_tour` | Every dungeon's look, the map, help and settings pages, the guardians, falling and waking, the King and the ending |
| `02_flow` | Checked step by step: inn, shop, a battle on AUTO, saving and loading, a chest, the stairs, the spring, a guardian lighting its lamp, falling with half the gold lost |
| `03_stuck` | That nothing can strand the player (see below) |
| `04_multiplayer` | Bluetooth Auto Link / Host / Join / Off menus, P2 companion sprite & map dot, Wave, Gift Tonic, Warp to P2, Join Boss Fight, live Co-op Battle Strikes & Blessings |
| `90_autoplay` | The autoplayer plays a new game to the end: walking, grinding, resting, shopping, healing and fighting on AUTO |
| `91_bosses` | Twenty fights against each guardian at its target level and gear |

### Never stuck

`03_stuck` checks three ways that the player can't get stuck:

- **`mapcheck`, every map, exhaustively.** The Vale is checked at each lamp stage, from Hearth's door:
  - each town and dungeon is reachable once its lamp is lit, and not before;
  - the tile below each place leads back home. That tile is where you come out of a dungeon, or wake at an inn.

  Each of the 12 dungeon floors is checked twice: chests shut and opened, lamp cold and lit. On each:
  - every floor tile is connected;
  - the stairs down, every chest, the spring and the altar can be reached from the way in;
  - there is a way back up from the stairs down.
- **Corner cases.** The screen is put to sleep while a fight or a town is opening. It must stay dark until woken, and the press that wakes it must only bring up the menu.
- **`monkey`, random presses.** Random taps, walks, runs, BOOT presses and holds, PWR taps, sleeps and wakes, and power cuts take turns with the autoplayer, three times through a whole game. It fails on any of these:
  - a scene change that never finishes;
  - the party standing inside a wall;
  - impossible HP or MP;
  - the screen waking by itself;
  - four minutes in which the autoplayer can't make anything happen.

The same check over 68 more seeds also passed: 52 runs with short random stretches and 16 three-hour runs that were mostly random presses.

### Balance

From the autoplayer, over seven seeds (it fights on AUTO, so its battles are quick):

| Point in the game | Play time | Battles | Level |
|---|---|---|---|
| Leaf Lamp lit | 4–6 min | 20–27 | 5–6 |
| Tide Lamp lit | 13–16 min | 67–78 | 12–14 |
| Flame Lamp lit | 21–24 min | 99–110 | 16–18 |
| The Hollow King falls | 40–46 min | 187–216 | 26–28 |

The party fell 0–3 times per game. A player choosing commands by hand will take longer, about 1½–2 hours.

Each guardian on AUTO, at its target level and gear (`91_bosses`):

| Guardian | Level, gear tier | Won | Fight length |
|---|---|---|---|
| BOGMAW | 6, 1 | 20 / 20 | 25 s |
| BRINE HULK | 12, 2 | 20 / 20 | 38 s |
| ASH DRAKE | 17, 3 | 18 / 20 | 57 s |
| HOLLOW KING | 22, 3 | 14 / 20 | 62 s |
| HOLLOW KING | 22, 4 (the chest gear) | 18 / 20 | 53 s |

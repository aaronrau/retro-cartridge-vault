# Lamplight: design

An original fantasy role-playing game in the Japanese style, for the round Waveshare
ESP32-S3-Touch-AMOLED-1.75C. It uses the genre's familiar machinery: an overworld, towns, dungeons,
a party, an active-time battle gauge, elemental magic, levels, inns and shops. It has its own
world, story, characters, monsters, spells, art and music.

## 1. Research

### The series studied

**Final Fantasy.**
- **Active Time Battle (ATB):** designed by Hiroyuki Ito for Final Fantasy IV (1991). It replaced fixed rounds with a gauge per character that fills with time; when it is full, that character acts.
- **Two modes:** in Active mode time keeps running while you pick commands; in Wait mode it stops while a menu is open.
- **The patent has run out:** Square's ATB patent (US 5,390,937, filed 1991) expired around 2010, so the mechanic is free to use.
- **Lineage:** Final Fantasy V added visible gauges and VI made them fill smoothly.
- **Recurring ideas:** a small party facing a row of monsters, elemental weaknesses, classes with their own spell lists, and an elemental quest to restore the world's balance.

**Ultima.**
- **The original overworld:** Ultima (1981, Apple II) is generally credited as the first tile-based "field" RPG: a top-down world map of terrain tiles with towns and dungeons on it.
- **Influence on the Japanese games:** Yuji Horii (Dragon Quest) and Hironobu Sakaguchi (Final Fantasy) both cite Ultima and Wizardry as influences.
- **What we take from it:** the overworld, towns as places on the map, and an open map gated by progress.

**Dragon Quest** (the other half of the genre's grammar).
- **Simple combat maths:** damage is `(attack − defence / 2) / 2` with low variance, so defence counts half as much as attack and fights don't stall.
- **Friendly defeat:** losing sends you back to the last inn with half your gold.
- **Spells:** a spell does a set range of damage or healing, and should beat a plain attack on average because it costs MP and a turn.

**Random encounters.**
- **Step counters:** the classic is a counter that each step reduces by an amount set by the terrain: plains 4, forest or desert 8 (Wikipedia's example).
- **No back-to-back fights:** a grace period after each battle prevents the "droughts and floods" players hate.
- **Typical rates:** the SNES Final Fantasy rolls 0–255 per step against an area rate of about 7–10.
- **Avoidance:** charms, items and settings that halve the rate are common.

**Games on watches.**
- **Short bursts:** Runeblade (Apple Watch) designed for play in 5–15 second bursts.
- **Big targets:** let input fire from anywhere rather than from small buttons.
- **Clear art:** high-contrast art reads best at this size.
- **A warning:** Square Enix's Cosmos Rings was criticised as an idle game that hardly needs you; battles must stay decisions, not waiting.

**Chiptune.**
- **Channel roles:** the NES sound is two pulse waves (melody and harmony, or arpeggios standing in for chords), a triangle (bass) and noise (drums).
- **Notation:** many Japanese computer RPGs of the 1980s were scored in MML (Music Macro Language): `t140 o4 l8 c d e f g4`.

**Pixel art.**
- **Grid:** 16 × 16 is the smallest tile grid that still reads well.
- **Ground:** draw grass as tufts, not blades.
- **Balance:** keep a tile's visual weight even, so the ground stays quiet and characters stand out.
- **Palette:** a small palette of ramps is enough.

### Sources

- [Active Time Battle (Wikipedia)](https://en.wikipedia.org/wiki/Active_Time_Battle)
- [Final Fantasy creators on the origins of ATB (Den of Geek)](https://www.denofgeek.com/games/final-fantasy-creators-secret-origins-atb-system-explained)
- [US 5,390,937 (Patent Arcade)](https://www.patentarcade.com/2019/07/u-s-patent-no-5390937-video-game-apparatus-method-and-device-for-controlling-same.html)
- [Five game mechanics legally protected (PC Gamer)](https://www.pcgamer.com/5-game-mechanics-legally-protected-by-the-companies-that-made-them)
- [The development of Ultima and its influence on Dragon Quest (Gigazine)](https://www.gigazine.net/gsc_news/en/20240120-apple-ii-ultima-development)
- [Final Fantasy development history (StrategyWiki)](https://www.strategywiki.org/wiki/Final_Fantasy/History)
- [Number punchers: how Final Fantasy and Dragon Quest handle combat math (Game Developer)](https://gamedeveloper.com/design/number-punchers-how-i-final-fantasy-i-and-i-dragon-quest-i-handle-combat-math)
- [Revisiting random encounters (Game Developer)](https://www.gamedeveloper.com/game-platforms/revisiting-random-encounters)
- [Random encounter (Wikipedia)](https://en.wikipedia.org/wiki/Random_encounter)
- [Playing with wearables: ultra-small game design (Game Developer)](https://gamedeveloper.com/design/playing-with-wearables-a-journey-in-ultra-small-game-design)
- [The making of Runeblade (PocketGamer.biz)](https://www.pocketgamer.biz/making-of-runeblade/)
- [Cosmos Rings review (Engadget)](https://www.engadget.com/2016/07/29/apple-watch-rpg-cosmos-rings/)
- [Chiptune composition (MusicRadar)](https://www.musicradar.com/tutorials/many-games-were-replete-with-quirky-arpeggios-an-abundance-of-pulse-wave-based-lead-melodies-and-generally-frantic-delivery-exploring-the-retro-video-game-inspired-chiptune-universe)
- [A world of tiles (OpenGameArt)](https://opengameart.org/content/chapter-8-a-world-of-tiles)
- [Pixelblog: side view tiles (Raymond Schlitter)](https://www.slynyrd.com/blog/2020/5/21/pixelblog-28-side-view-tiles)

### What Lamplight takes, and what it leaves

- **Takes the genre's machinery:**
  - an overworld of tiles;
  - towns, dungeons and an inn;
  - a party of three;
  - ATB gauges with a Wait mode;
  - fire, ice, bolt and holy magic with weaknesses;
  - levels and equipment tiers;
  - a step-counter encounter system with a grace period;
  - defeat costing half your gold.
- **Leaves out:** every name, character, monster, spell name, story beat, tune and visual style of any existing game.

## 2. The game

### Story

- **The threat:** three Great Lamps keep the Dusk, a living fog that breeds monsters, out of the Vale. The Hollow King has snuffed them out, and the fog is creeping in.
- **The party:** Bram the knight, Sable the mage and Wren the cleric set out from the village of Hearth.
- **The quest:** relight the Leaf Lamp (Moss Grotto), the Tide Lamp (Tide Caves) and the Flame Lamp (Cinder Peak), then climb the Hollow Spire.
- **Gating:** each lamp lit burns away one wall of Dusk on the map, which opens the next region.

### The party

| Hero | Class | Strengths | Learns (level) |
|---|---|---|---|
| BRAM | Knight | HP, attack, defence | CLEAVE 4 (all foes), SUNDER 9 (ignores defence), RALLY 14 (party attack up) |
| SABLE | Mage | magic, MP | SPARK 1 (fire), FROST 3 (ice), BOLT 5 (bolt), BLAZE 9, HAIL 12, STORM 15 (all foes), NOVA 20 |
| WREN | Cleric | speed, healing | MEND 1, CLEANSE 4 (poison), LIGHT 6 (holy), HYMN 10 (heal all), REKINDLE 13 (revive), AEGIS 17 (party defence up) |

### The world

| Map | Size | Notes |
|---|---|---|
| Overworld | 64 × 48 tiles of 16 px | Hand-drawn in `world.c`: grass, forest, hills, mountains, rivers, sea, beach, roads, bridges, swamp and walls of Dusk |
| Towns | — | HEARTH, BRINEWICK, EMBERFORD. Shown as a scene with INN, SHOP, TALK, LEAVE (towns on a watch are a menu, not a walk) |
| Dungeons | 32 × 32 per floor | MOSS GROTTO (2 floors), TIDE CAVES (3), CINDER PEAK (3), HOLLOW SPIRE (4). Floors are generated from a fixed seed: rooms, corridors, stairs and 2 chests. The last floor has a spring in the room you arrive in (walk into it: full heal and a save), and the lamp's altar and its guardian in the farthest room |

**Regions:**
- **How they are found:** a flood fill from Hearth with every Dusk wall closed. Region 1 is what lighting the first lamp adds, and so on.
- **What they set:** the monsters you meet and the danger.

### Battle (ATB, Wait mode by default)

- **Gauges:** every combatant has a gauge that fills at `(SPD + 30) / 60` per second, so full in 1–2 s.
- **Choosing:**
  - When a hero's gauge is full, a panel of six commands opens: FIGHT, MAGIC (or SKILL), ITEM, GUARD, RUN, AUTO.
  - In Wait mode, time stops while you choose.
  - BOOT is a quick FIGHT on the first foe; holding it for 0.6 s turns AUTO on or off.
- **AUTO:** the party chooses for itself, in this order: revive the fallen (REKINDLE, or a feather in a hard fight), heal (HYMN when two are hurt, MEND below half, a TONIC below 30%), cure poison, then the buffs in guardian fights, then the spell that does the most damage counting weaknesses, else FIGHT on the weakest foe. A tap on the screen hands control back.
- **Targets:** tap a foe or a hero. With one target, it is picked for you.
- **Physical damage:** `max(1, ATK − DEF/2) × (0.875…1.125)`.
  - Hit chance is 96%, minus the foe's evasion.
  - Critical hits (Bram 6%, others 3%) do `ATK × 1.5` and ignore defence.
  - GUARD halves damage until the hero's next turn.
- **Magic:** `(power + MAG) × (0.875…1.125) × element`, where the element factor is ×1.5 if weak and ×0.5 if resistant. Spells that hit every foe do ×0.75 each.
  - A monster's magic on a hero is reduced by `(DEF + MAG) / 4`, and by a quarter more under AEGIS.
- **Healing:** `power + 1.5 × MAG`.
- **Status:** poison takes 1/16 of max HP each turn. RALLY and AEGIS last 4 turns.
- **Winning:** every hero still standing gets all the EXP. Gold goes to the party, and some monsters drop an item.
- **Losing:** "The light fades…" You wake at the last inn with half your gold and full health. There is no game-over screen.
- **Running:** `55 + 2 × (heroes' average SPD − foes' average SPD)`, kept within 25–90%. You can't run from guardians.
- **Guardians** (tuned with the simulator's boss bench, 20 fights each on AUTO at the target level):

  | Guardian | HP | ATK | MAG | Moves | At its target level |
  |---|---|---|---|---|---|
  | BOGMAW | 560 | 27 | 18 | TONGUE (hard hit), BELCH (poison on all) | won 20/20, 25 s |
  | BRINE HULK | 1700 | 52 | 38 | CRUSH, RIPTIDE (all); weak to bolt | won 20/20, 38 s |
  | ASH DRAKE | 3000 | 72 | 56 | FIRE BREATH (on all), ROAR (empties the heroes' gauges); weak to ice | won 18/20, 57 s |
  | HOLLOW KING | 3800 | 84 | 66 | SNUFF (all), DARK; weak to holy | won 14/20 in Emberford gear, 18/20 in the chest gear |

### Encounters

- **The counter:** a danger counter starts at 40–80. Each step takes 2 on a road, 4 on grass or sand, 6 in forest or hills, 7 in swamp and 5 on a dungeon floor. At zero a battle starts.
- **What that means:** roughly 10–20 steps between fights on grass, twice that on roads.
- **Grace period:** after each battle or map change the counter restarts high, so fights never come back to back.
- **Setting:** ENCOUNTERS: FEWER halves the cost of each step.

### Levels and money

- **EXP curve:** EXP to the next level is `round(9 × L^1.85)`.
- **Target levels:** about 6 at the first guardian, 12 at the second, 17 at the third and 22 at the Hollow King.
- **Shops:** each town's shop sells the next tier of weapon and armour for each hero, plus TONIC (heal 60), MANA DEW (25 MP), EMBER FEATHER (revive at half HP) and ANTIDOTE.
- **Chests:** two a floor. Cinder Peak's hold each hero's best weapon and the Hollow Spire's their best armour (tier 4, not sold anywhere); the rest hold items or gold.
- **Buying:** a weapon or armour bought is worn at once.

### Screens on a round display (155 × 155 logical, 3× on the panel)

- **Field:**
  - the leader walks in the middle, with the view about 10 tiles across;
  - the rim shows a marker toward the next goal (next town, dungeon, stairs or altar);
  - mini HP bars show while anyone is hurt.
- **Battle:**
  - foes in the upper half;
  - the three heroes along the bottom, each with HP, an HP bar, a gauge and MP;
  - a message line between them;
  - while a hero chooses, the 3 × 2 command panel covers the message line and the heroes' sprites, with tabs for the hero's name and MP above it. The foes stay in sight, and so do everyone's HP, gauges and MP below it;
  - damage to a hero pops up over their sprite, below the message line;
  - spell and item lists are a bigger 2-column panel, sized to what the hero has.
- **Text:** a box of up to three 19-character lines. Tap or BOOT moves it on.
- **Menu (PWR):** RESUME, PARTY, ITEMS, MAGIC (healing out of battle), MAP, HELP, SETTINGS, SAVE.
  - SETTINGS holds sound, battle WAIT/ACTIVE and encounters NORMAL/FEWER.

### Controls

| Input | Field | Battle | Text and menus |
|---|---|---|---|
| Finger held | walk toward it (4 ways) | — | — |
| Tap | — | pick a command or target | next / press a button |
| BOOT tap | — | quick FIGHT | next |
| BOOT hold | run (double speed) | AUTO on or off (0.6 s) | — |
| PWR tap | the menu | the menu (battle pauses) | close the menu |
| PWR hold | save and sleep | save and sleep | — |

### Sound

- **The mixer:** one mixer, four music voices (two pulse, a triangle and noise drums), four effect voices, and SAM for the narrator.
- **The music:** ten short original loops written in MML: title, field, town, dungeon, battle, guardian, victory, inn, the light fading, and dawn (the ending). The same synthesiser code runs on the board and in the simulator, which can write a WAV to listen to.

### Saving

- **Where:** the 64 KB `lamp` partition at 0xFE0000, the 64 KB below Ring Road's save. Both live in Chomp's unused audio area, so all three games keep their saves.
- **When:** at an inn, at a dungeon spring, after a lamp is lit, from the menu (SAVE), on PWR hold, and every 90 s of walking when something has changed.

## 3. Architecture

Same split as Ring Road:
- **The game is portable C:** the board and a PC simulator (`host/`) both run it, the simulator writing PNG frames and checking scripted scenarios.
- **The board files are adapted from Ring Road:** screen.c (8-bit band renderer with dirty tiles), input.c, store.c, console.c and audio.c.

| File | What it does |
|---|---|
| `main/data.c` | Heroes, growth, spells, items, equipment, monsters, encounter groups, shops, town talk |
| `main/world.c` | The overworld map, regions behind each wall of Dusk, and the dungeon floor generator |
| `main/art.c` | Tiles and sprites as text pixel art, built into 8-bit images at start; palette swaps for monster variants |
| `main/game.c` | The field: walking, encounters, towns, chests, stairs, the story, the menu, save/load |
| `main/battle.c` | ATB battles: gauges, commands, targets, damage, magic, items, monster AI, rewards |
| `main/draw.c` | Field, battle, town, text box, menu and title drawing |
| `main/music.c` | The MML songs, the sequencer and the synthesiser (shared by the board and the simulator) |
| `main/help.c` | The help pages |

## 4. Build order

1. Research and this design. ✔
2. Skeleton from Ring Road's platform: board files, simulator, build. ✔
3. Palette, art, world map, field walking, drawing. ✔
4. Battles, data tables, levels. ✔
5. Towns, shops, inn, dungeons, chests, guardians, story, ending. ✔
6. Menu, help, settings, save. ✔
7. Music and effects. ✔
8. Simulator scenarios and an autoplayer that finishes the game; balance. ✔ (seven seeds finish in 40–46 minutes of play; see the README)
9. Board: build, flash, measure, README, commit. ✔ (30–32 fps, 1–3.6 ms CPU per frame)

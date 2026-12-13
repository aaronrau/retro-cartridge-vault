// Lamplight's internals, shared by game.c, battle.c, world.c, data.c, art.c and draw.c.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "game.h"
#include "gfx.h"
#include "mp.h"
#include "plat.h"

#define PI_F  3.14159265f
#define TS    16             /* a map tile, in logical pixels */
#define OW_W  64             /* the overworld */
#define OW_H  48
#define DG_N  32             /* a dungeon floor */
#define NHERO 3
#define MAXFOE 3

/* ------------------------------------------------------------------ tiles */

enum {
    /* overworld */
    T_SEA, T_GRASS, T_FLOWERS, T_FOREST, T_HILLS, T_MOUNT, T_SAND, T_ROAD, T_BRIDGE, T_SWAMP, T_ASH,
    T_DUSK1, T_DUSK2, T_DUSK3, T_TOWN, T_CAVE, T_PEAK, T_SPIRE,
    /* dungeons */
    T_FLOOR, T_WALL, T_DOWN, T_UP, T_CHEST, T_CHEST_OPEN, T_ALTAR, T_ALTAR_LIT, T_SPRING,
    T_COUNT
};

/* places on the overworld: three towns, then four dungeons */
enum { PL_HEARTH, PL_BRINE, PL_EMBER, PL_MOSS, PL_TIDE, PL_CINDER, PL_SPIRE, PL_COUNT };
#define NTOWN 3
#define NDUNGEON 4
typedef struct {
    const char *name;
    int8_t x, y;              /* overworld tile */
} place_t;
extern place_t PLACES[PL_COUNT];

/* encounter zones */
enum { Z_MEADOW, Z_VALE, Z_MOSS, Z_COAST, Z_TIDE, Z_ASH, Z_CINDER, Z_SPIRE, Z_COUNT };

/* ------------------------------------------------------------------ data (data.c) */

enum { EL_NONE, EL_FIRE, EL_ICE, EL_BOLT, EL_HOLY };
#define ELB(e) (1u << (e))

enum { HERO_BRAM, HERO_SABLE, HERO_WREN };
enum { ST_HP, ST_MP, ST_ATK, ST_DEF, ST_MAG, ST_SPD };

typedef struct {
    const char *name, *cls;
    float base[6], grow[6];   /* HP MP STR DEF MAG SPD at level 1, and per level after */
    uint8_t crit;             /* percent */
    uint8_t spells[8];        /* spell ids, SP_NONE-terminated, with the level each is learnt */
    uint8_t learn[8];
} hero_class_t;
extern const hero_class_t CLASSES[NHERO];

enum { TG_FOE, TG_FOES, TG_ALLY, TG_ALLIES, TG_DEAD, TG_SELF };
enum { SK_PHYS, SK_MAGIC, SK_HEAL, SK_REVIVE, SK_CURE, SK_RALLY, SK_AEGIS, SK_POISON };
enum {
    SP_NONE, SP_CLEAVE, SP_SUNDER, SP_RALLY,
    SP_SPARK, SP_FROST, SP_BOLT, SP_BLAZE, SP_HAIL, SP_STORM, SP_NOVA,
    SP_MEND, SP_CLEANSE, SP_LIGHT, SP_HYMN, SP_REKINDLE, SP_AEGIS,
    SP_COUNT
};
typedef struct {
    const char *name;
    uint8_t mp, kind, target, element;
    uint16_t power;           /* magic: base damage; heal: base healing; phys: percent of an attack */
} spell_t;
extern const spell_t SPELLS[SP_COUNT];

enum { IT_TONIC, IT_DEW, IT_FEATHER, IT_ANTIDOTE, IT_COUNT };
typedef struct {
    const char *name, *tag;   /* the full name, and a short one for narrow buttons */
    uint16_t price, power;
    uint8_t kind, target;     /* SK_HEAL / SK_REVIVE / SK_CURE, and TG_ALLY / TG_DEAD; MP for DEW */
} item_t;
extern const item_t ITEMS[IT_COUNT];

#define NTIER 5
enum { EQ_WEAPON, EQ_ARMOR };
typedef struct {
    const char *name;
    uint16_t price;           /* 0: not sold (the start, or found) */
    uint8_t atk, def, mag;
} equip_t;
extern const equip_t EQUIP[NHERO][2][NTIER];

enum { FAM_BLOB, FAM_BAT, FAM_WOLF, FAM_SHROOM, FAM_WISP, FAM_CRAB, FAM_BONES, FAM_SERPENT, FAM_IMP, FAM_GOLEM,
       FAM_TOAD, FAM_HULK, FAM_DRAKE, FAM_KING, FAM_COUNT };
#define FAM_BOSS FAM_TOAD
enum { FS_NONE, FS_SPORES, FS_CHILL, FS_WAVE, FS_EMBER, FS_DARK, FS_TONGUE, FS_BELCH, FS_CRUSH, FS_RIPTIDE,
       FS_SHELL, FS_BREATH, FS_ROAR, FS_SNUFF, FS_COUNT };
typedef struct {
    const char *name;
    uint8_t fam, var;         /* drawing and its palette swap */
    uint16_t hp;
    uint8_t atk, def, mag, spd, evade;
    uint16_t exp, gold;
    uint8_t weak, resist;     /* element bits */
    uint8_t skill, skill_pct, skill2;
    uint8_t drop, drop_pct;   /* item, or 255 */
} enemy_t;
enum {
    E_GLOOP, E_DUSKBAT, E_THORNWOLF, E_SPORECAP, E_FOGWISP, E_BOGMAW,
    E_BRINEGLOOP, E_SHORECRAB, E_REEFHOUND, E_SEABAT, E_DROWNED, E_SERPENT, E_HULK,
    E_MAGMAGLOOP, E_ASHHOUND, E_CINDERBAT, E_EMBERIMP, E_CLAYGOLEM, E_DRAKE,
    E_HOLLOWGLOOP, E_BONEKNIGHT, E_VOIDWISP, E_HOLLOWIMP, E_OBSIDIAN, E_KING,
    E_COUNT
};
extern const enemy_t ENEMIES[E_COUNT];
extern const char *const FOE_SKILL_NAMES[FS_COUNT];

typedef struct { uint8_t e[MAXFOE]; uint8_t weight; } group_t;
/** A random group for a zone; n = how many foes. */
const group_t *zone_group(int zone);
/** The guardian of dungeon d. */
int dungeon_boss(int d);

typedef struct {
    const char *name;
    uint16_t inn;             /* price of a night */
    uint8_t tier;             /* the gear tier its shop sells */
    const char *talk[3][3];   /* lines by progress (lamps lit 0, 1, 2+), NULL-terminated */
} town_t;
extern const town_t TOWNS[NTOWN];

typedef struct { uint8_t kind, what, n; } chest_t;   /* kind 0: item what x n; 1: gold n*10; 2: gear what */
/** What chest k (0..1) of a floor holds. */
chest_t chest_contents(int dungeon, int floor, int k);
extern const uint8_t DUNGEON_FLOORS[NDUNGEON];

/** Total EXP needed to reach level L (L >= 1). */
uint32_t exp_for_level(int lv);

/* ------------------------------------------------------------------ the world (world.c) */

extern uint8_t ow_tile[OW_H][OW_W];
extern uint8_t ow_region[OW_H][OW_W];   /* 0..3: which lamps must be lit to reach it */
extern uint8_t dg[DG_N][DG_N];          /* the current dungeon floor */
typedef struct { int8_t x, y; } pt_t;
extern pt_t dg_up, dg_down, dg_chest[2], dg_altar, dg_spring;   /* the spring: the last floor only, else -1 */
void world_init(void);
/** Build floor f of dungeon d into dg[][] (deterministic). */
void dungeon_build(int d, int f);
int map_tile(int map, int x, int y);    /* map 0 = overworld; out of range is sea or wall */
bool tile_walkable(int t);
int tile_danger(int t);                 /* encounter cost of a step */

/* ------------------------------------------------------------------ art (art.c) */

#define HERO_W 16
#define FOE_W  24
#define BOSS_W 32
extern uint8_t art_tile[T_COUNT][2][TS * TS];          /* two animation frames */
extern uint8_t art_obj[T_COUNT][2][TS * TS];           /* upright 2.5D billboard overlay (0 = transparent) */
extern uint8_t art_walk[3][3][16 * 16];                /* Bram on the field: down, up, side; standing, two steps */
extern uint8_t art_party_walk[NHERO][3][3][16 * 16];   /* all 3 FF heroes on the field (Bram, Sable, Wren) */
extern uint8_t art_hero[NHERO][2][16 * 16];            /* in battle: standing, acting */
void art_init(void);
/** Re-colour the dungeon tiles for dungeon d. */
void art_dungeon(int d);
/** A monster's picture into dst (FOE_W or BOSS_W square); returns its size. */
int art_foe(int enemy, uint8_t *dst);

/* ------------------------------------------------------------------ the state */

enum { MODE_TITLE, MODE_FIELD, MODE_TOWN, MODE_BATTLE, MODE_MENU, MODE_DARK, MODE_END };
enum { MENU_MAIN, MENU_PARTY, MENU_ITEMS, MENU_MAP, MENU_HELP, MENU_SET, MENU_PICK, MENU_CAST, MENU_MP };
enum { TOWN_MAIN, TOWN_SHOP_GEAR, TOWN_SHOP_ITEMS };
enum { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP };
enum { AFTER_NONE, AFTER_TITLE, AFTER_END, AFTER_BOSS, AFTER_LAMP, AFTER_WAKE, AFTER_FIELD };
#define MSG_MAX 16
#define MSG_LEN 64

typedef struct {
    uint8_t lv, poison;
    int16_t hp, mp;
    uint32_t exp;
    uint8_t weapon, armor;    /* tiers */
} hero_t;

typedef struct {
    float t, mode_t;
    uint8_t mode, menu_from;
    /* the party */
    hero_t hero[NHERO];
    uint32_t gold;
    uint8_t items[IT_COUNT];
    uint8_t lamps;            /* bit per lamp lit */
    uint8_t won;
    uint16_t chests[NDUNGEON];
    uint8_t inn;              /* the town you wake in */
    uint32_t steps, battles;
    float play_s;
    /* where */
    uint8_t map, floor;       /* map 0 = overworld, 1 + d = dungeon d */
    int16_t px, py, fx, fy;   /* standing on (px, py); walking there from (fx, fy) while mv < 1 */
    float mv;
    uint8_t dir, step_frame;
    int danger;
    /* input */
    bool touch, touch_moved;
    float tx, ty, tx0, ty0, touch_t0;
    bool boot;
    float boot_t0;
    bool boot_long;           /* this press already did its hold action */
    /* a town */
    uint8_t town, town_page;
    uint8_t talk_i;
    /* the menu */
    uint8_t menu, menu_hero, menu_item, menu_spell, help_page, menu_ret;
    float menu_anim;
    /* the text box */
    char msg[MSG_MAX][MSG_LEN];
    uint8_t msg_n, msg_after;
    float msg_t;
    /* the iris between scenes: closing (wipe 0 -> 1), then the action, then opening */
    float wipe;
    int8_t wipe_dir;
    uint8_t wipe_act;
    int16_t wipe_a, wipe_b;
    /* banner */
    char banner[24];
    float banner_t;
    /* settings */
    uint8_t sound, battle_active, enc_fewer;
    bool god, enc_off, autob;
    bool dirty;
    float save_t;
    uint8_t song;
    /* where a scene change takes the party (go_x < 0: at the stairs up, -2: the stairs down) */
    uint8_t go_map, go_floor;
    int16_t go_x, go_y;
    uint8_t shop_hero, title_sure;
    float bump_t, inn_t, end_t, look_t;
    uint16_t defeats;
    /* Bluetooth multiplayer */
    mp_t mp;
} world_t;
extern world_t W;

/* ------------------------------------------------------------------ helpers */

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int rndi(int n) { return n > 0 ? (int)(plat_rand() % (uint32_t)n) : 0; }
static inline float rndf(void) { return (plat_rand() & 0xFFFFFF) / 16777216.0f; }

/* game.c */
int hero_stat(int h, int stat);         /* with equipment */
int hero_max(int h, int stat);          /* ST_HP or ST_MP maximum */
bool hero_up(int h);
bool hero_knows(int h, int spell);
void say(const char *text);
void msg_push(const char *text);        /* '\n' between lines; at most 3 lines of 19 */
void banner(const char *text, float secs);
void sfx(sfx_t s);
void give_exp(uint32_t exp, char *out, int n);
void party_wake(void);                  /* after a defeat: the last inn */
void game_save(void);
int zone_here(void);
void set_song(uint8_t s);
void go_field(void);
/** battle.c calls this once a fight is over: 0 won, 1 lost, 2 fled. */
void game_battle_over(int result, uint32_t exp, uint32_t gold, int drop);
/** mp.c helpers into game.c */
void game_mp_warp(int map, int floor, int tx, int ty);
void game_mp_join_battle(const uint8_t *foes, int n, bool boss);

/* battle.c */
void battle_start(const uint8_t *foes, int n, bool boss);
void battle_step(float dt);
void battle_tap(float x, float y);
void battle_boot(bool hold);
void battle_draw(const band_t *B);
bool battle_busy(void);                 /* still running (not won, lost or fled) */
void battle_status(char *buf, int n);
float battle_foe_hp_frac(void);   /* what the foes have left, 0..1 (for tests) */
int battle_ready_hero(void);            /* the hero choosing now, or -1 */
bool battle_choosing(void);
int battle_frame_ms(void);
void battle_get_foes(uint8_t foes[MAXFOE], bool *boss);
bool battle_coop_strike(int element, int dmg, int hero_id, bool all_foes);
bool battle_coop_heal(int amount, int hero_id);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);
void draw_big(const band_t *B, int row, const char *t, uint8_t tc, const char *v, uint8_t vc);
void draw_grid(const band_t *B, int i, const char *t, uint8_t tc, bool on);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge);
void draw_panel(const band_t *B, int x, int y, int w, int h);
void draw_bar(const band_t *B, int x, int y, int w, int h, float f, uint8_t c, uint8_t bg);
void draw_msgbox(const band_t *B);

/* Screen layouts, shared by game.c (taps) and draw.c (drawing).
 * BIG: one column of wide buttons. GRID: two columns of four. CMD: the battle's commands, 3 x 2. */
#define BIG_Y0 30
#define BIG_DY 18
#define BIG_BH 15
#define BIG_BW 106
#define GRID_Y0 33
#define GRID_DY 23
#define GRID_BH 20
#define GRID_BW 56
#define GRID_X0 21          /* the left column; the right one starts 2 px after it ends */
#define CMD_Y0 77          /* the battle commands: low, over the line and the heroes' sprites, */
#define CMD_DY 16          /* so the foes stay in sight and the HP and MP rows below stay too */
#define CMD_BH 14
#define CMD_BW 40
#define CMD_X0 15
static inline int big_row(float x, float y, int rows)
{
    if (fabsf(x - LC) > BIG_BW / 2 + 4) return -1;
    int r = (int)floorf((y - BIG_Y0 + 1.5f) / BIG_DY);
    if (r < 0 || r >= rows) return -1;
    return y - (BIG_Y0 + r * BIG_DY) <= BIG_BH + 1.5f ? r : -1;
}
static inline int grid_cell(float x, float y, int n)
{
    int c = x < LC ? 0 : 1;
    if (x < GRID_X0 - 4 || x > GRID_X0 + 2 * GRID_BW + 6) return -1;
    int r = (int)floorf((y - GRID_Y0 + 2) / GRID_DY);
    if (r < 0 || r > 3 || y - (GRID_Y0 + r * GRID_DY) > GRID_BH + 2) return -1;
    int i = r * 2 + c;
    return i < n ? i : -1;
}
static inline int cmd_cell(float x, float y)
{
    int c = (int)floorf((x - CMD_X0 + 1) / (CMD_BW + 2));
    int r = (int)floorf((y - CMD_Y0 + 1) / CMD_DY);
    if (c < 0 || c > 2 || r < 0 || r > 1) return -1;
    return r * 3 + c;
}
/* the battle: where things stand */
#define FOE_Y   44          /* centre of the foes */
#define LINE_Y  80          /* the message line */
#define STRIP_Y 89          /* the heroes' strip */
static inline int hero_col_x(int h) { return LC + (h - 1) * 34; }

/* music.c */
#include "music.h"

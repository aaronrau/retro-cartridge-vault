// Monster Vale shared world state W, bit-packed flash save layout, and Encyclopedia bitmasks.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "battle.h"
#include "game.h"
#include "gfx.h"
#include "mons.h"
#include "mp.h"
#include "plat.h"
#include "world.h"

#define PI_F 3.14159265f

enum { MODE_STARTER, MODE_FIELD, MODE_BATTLE, MODE_MAP, MODE_DEX, MODE_MENU, MODE_TEAM, MODE_WAGER, MODE_BT, MODE_DARK };
enum { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP };

/* Bit-level optimized Flash Save Record (288 bytes total -> fits all 64 owned creatures + 64-bit Dex masks!) */
typedef struct {
    uint8_t ver;
    uint8_t sound;
    uint8_t starter_picked;
    uint8_t nmon;
    uint16_t npc_wins, pvp_wins, pvp_losses;
    int8_t px, py;
    uint64_t dex_seen;              /* 64-bit bitmask: 1 bit per species (8 bytes!) */
    uint64_t dex_caught;            /* 64-bit bitmask: 1 bit per species (8 bytes!) */
    uint32_t box_pack[MAX_OWNED];   /* 32-bit bit-packed creatures: 64 * 4 = 256 bytes! */
} save_rec_t;

typedef struct {
    uint8_t mode;
    float t, mode_t;

    /* player walking around the 48x48 fantasy world */
    int16_t px, py, fx, fy;
    float mv;
    uint8_t dir, step_frame;
    int danger;
    bool enc_off;

    /* collection & 64-creature bitmask Encyclopedia */
    mon_t box[MAX_OWNED];           /* slots 0..2 = active party; 3..63 = full 64-slot collection */
    uint8_t nmon;
    uint64_t dex_seen;
    uint64_t dex_caught;
    uint8_t dex_idx;                /* currently inspected creature in Encyclopedia (0..63) */
    uint16_t npc_wins;
    bool starter_picked;
    uint8_t starter_idx;            /* 0=Pyrokit, 1=Dewfin, 2=Mosskin */
    int8_t team_scroll;
    int8_t wager_scroll;
    uint8_t sound;                  /* 0=off, 1=low, 2=full */

    /* overworld toast banner */
    char banner_a[28], banner_b[28];
    float banner_t;

    /* touch / buttons */
    bool touch, touch_moved;
    float tx, ty, tx0, ty0, touch_t0;

    /* multiplayer */
    mp_t mp;
} world_t;

extern world_t W;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline void dex_mark_seen(uint8_t sp)   { if (sp < MON_SPECIES) W.dex_seen |= (1ULL << sp); }
static inline void dex_mark_caught(uint8_t sp) { if (sp < MON_SPECIES) { W.dex_seen |= (1ULL << sp); W.dex_caught |= (1ULL << sp); } }
static inline bool dex_is_seen(uint8_t sp)     { return sp < MON_SPECIES && ((W.dex_seen >> sp) & 1ULL) != 0; }
static inline bool dex_is_caught(uint8_t sp)   { return sp < MON_SPECIES && ((W.dex_caught >> sp) & 1ULL) != 0; }
static inline int dex_count(uint64_t mask)     { return __builtin_popcountll(mask); }

uint32_t wrand(void);
int wrandi(int n);

void game_banner(const char *a, const char *b, float secs);
void game_sfx(sfx_t s);
void game_save_now(void);

int game_active_count(void);
bool game_add_mon(const mon_t *m);
bool game_remove_mon(int slot);
void game_make_lead(int slot);
void game_heal_all(void);
void game_sync_party_from_battle(void);
void game_on_battle_done(void);

/* draw.c */
void draw_prepare(void);
void draw_band(const band_t *B);

/* Layout helpers shared by draw.c and game.c */
#define BIG_Y0 30
#define BIG_DY 18
#define BIG_BH 15
#define BIG_BW 106
static inline int big_row(float x, float y, int rows)
{
    if (fabsf(x - LC) > BIG_BW / 2.0f + 5.0f) return -1;
    int r = (int)floorf((y - BIG_Y0 + 1.5f) / BIG_DY);
    if (r < 0 || r >= rows) return -1;
    return y - (BIG_Y0 + r * BIG_DY) <= BIG_BH + 1.5f ? r : -1;
}

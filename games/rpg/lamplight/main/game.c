// Lamplight: the rules outside battle. The title, walking the Vale and its dungeons, random
// encounters, towns (inn, shop, talk), chests, stairs, the lamps and their keepers, the story, the
// PWR menu, saving. See DESIGN.md.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "help.h"

world_t W;

const char *const SET_NAMES[SET_COUNT_] = {"gold", "level", "lamps", "map", "heal", "sound", "enc",
                                            "battle", "wipe", "god", "items", "auto", "gear"};

#define STEP (1.0f / 60)
#define SAVE_MAGIC 0x3150414Cu   /* "LAP1" */
#define WALK_TPS 4.5f            /* tiles a second */
#define RUN_TPS 8.0f
#define WIPE_S 0.35f

typedef struct {
    uint32_t magic;
    uint8_t lamps, won, inn, map, floor, dir, sound, battle_active, enc_fewer, pad[3];
    int16_t px, py;
    uint32_t gold, steps, battles;
    float play_s;
    uint16_t chests[NDUNGEON];
    uint8_t items[IT_COUNT];
    hero_t hero[NHERO];
} save_t;
_Static_assert(sizeof(save_t) <= 480, "the save must fit one flash slot");

static const char *const LAMP_NAMES[3] = {"LEAF LAMP", "TIDE LAMP", "FLAME LAMP"};
static const int8_t DX[4] = {0, -1, 1, 0}, DY[4] = {1, 0, 0, -1};   /* DIR_DOWN, LEFT, RIGHT, UP */

/* scene changes, done while the iris is shut */
enum { WA_NONE, WA_BATTLE, WA_FIELD, WA_TOWN_IN, WA_TOWN_OUT, WA_GO, WA_WAKE, WA_END, WA_TITLE };

static uint8_t s_foes[MAXFOE], s_nfoe;
static bool s_boss;
static bool s_had_save;

/* ------------------------------------------------------------------ events */

#define QN 32
static game_ev_t s_q[QN];
static int s_qh, s_qt;
static float s_acc;

void game_post(const game_ev_t *e)
{
    plat_lock();
    int n = (s_qt + 1) % QN;
    if (n != s_qh) {
        s_q[s_qt] = *e;
        s_qt = n;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool pop(game_ev_t *e)
{
    plat_lock();
    bool ok = s_qh != s_qt;
    if (ok) {
        *e = s_q[s_qh];
        s_qh = (s_qh + 1) % QN;
    }
    plat_unlock();
    return ok;
}

/* ------------------------------------------------------------------ words and sounds */

void say(const char *text)
{
    if (W.sound) plat_say(text);
    plat_log("say: %s", text);
}

void sfx(sfx_t s)
{
    if (W.sound) plat_sfx(s);
}

void set_song(uint8_t s) { W.song = s; }

void msg_push(const char *text)
{
    if (W.msg_n >= MSG_MAX) return;
    snprintf(W.msg[W.msg_n++], MSG_LEN, "%.*s", MSG_LEN - 1, text);
    if (W.msg_n == 1) W.msg_t = 0;
    plat_log("msg: %s", text);
}

void banner(const char *text, float secs)
{
    snprintf(W.banner, sizeof(W.banner), "%.*s", (int)sizeof(W.banner) - 1, text);   /* cut to fit */
    W.banner_t = secs;
}

/* ------------------------------------------------------------------ the party */

int hero_max(int h, int stat)
{
    const hero_class_t *c = &CLASSES[h];
    return (int)(c->base[stat] + c->grow[stat] * (W.hero[h].lv - 1));
}

int hero_stat(int h, int stat)
{
    int v = hero_max(h, stat);
    const equip_t *w = &EQUIP[h][EQ_WEAPON][W.hero[h].weapon], *a = &EQUIP[h][EQ_ARMOR][W.hero[h].armor];
    if (stat == ST_ATK) v += w->atk + a->atk;
    if (stat == ST_DEF) v += w->def + a->def;
    if (stat == ST_MAG) v += w->mag + a->mag;
    return v;
}

bool hero_up(int h) { return W.hero[h].hp > 0; }

bool hero_knows(int h, int spell)
{
    for (int i = 0; i < 8 && CLASSES[h].spells[i]; i++)
        if (CLASSES[h].spells[i] == spell) return W.hero[h].lv >= CLASSES[h].learn[i];
    return false;
}

static void heal_all(void)
{
    for (int h = 0; h < NHERO; h++) {
        W.hero[h].hp = (int16_t)hero_max(h, ST_HP);
        W.hero[h].mp = (int16_t)hero_max(h, ST_MP);
        W.hero[h].poison = 0;
    }
}

static void new_party(void)
{
    memset(W.hero, 0, sizeof(W.hero));
    for (int h = 0; h < NHERO; h++) W.hero[h].lv = 1;
    heal_all();
    W.gold = 40;
    memset(W.items, 0, sizeof(W.items));
    W.items[IT_TONIC] = 3;
    W.items[IT_ANTIDOTE] = 1;
    W.lamps = 0, W.won = 0, W.inn = PL_HEARTH;
    memset(W.chests, 0, sizeof(W.chests));
    W.steps = W.battles = 0, W.play_s = 0;
    W.map = 0, W.floor = 0;
    W.px = W.fx = PLACES[PL_HEARTH].x, W.py = W.fy = (int16_t)(PLACES[PL_HEARTH].y + 1);
    W.mv = 1, W.dir = DIR_DOWN;
}

/* EXP for everyone standing; level-ups and new spells go into the text box */
void give_exp(uint32_t exp, char *out, int n)
{
    (void)out, (void)n;
    for (int h = 0; h < NHERO; h++) {
        if (!hero_up(h)) continue;
        hero_t *x = &W.hero[h];
        x->exp += exp;
        int lv0 = x->lv;
        while (x->lv < 30 && x->exp >= exp_for_level(x->lv + 1)) {
            int hp0 = hero_max(h, ST_HP), mp0 = hero_max(h, ST_MP);
            x->lv++;
            x->hp = (int16_t)(x->hp + hero_max(h, ST_HP) - hp0);
            x->mp = (int16_t)(x->mp + hero_max(h, ST_MP) - mp0);
        }
        if (x->lv == lv0) continue;
        char t[MSG_LEN];
        snprintf(t, sizeof(t), "%s is now\nlevel %d!", CLASSES[h].name, x->lv);
        msg_push(t);
        sfx(SFX_LEVEL);
        for (int i = 0; i < 8 && CLASSES[h].spells[i]; i++)
            if (CLASSES[h].learn[i] > lv0 && CLASSES[h].learn[i] <= x->lv) {
                snprintf(t, sizeof(t), "%s learns\n%s!", CLASSES[h].name, SPELLS[CLASSES[h].spells[i]].name);
                msg_push(t);
            }
    }
}

/* ------------------------------------------------------------------ saving */

void game_save(void)
{
    save_t s;
    memset(&s, 0, sizeof(s));
    s.magic = SAVE_MAGIC;
    s.lamps = W.lamps, s.won = W.won, s.inn = W.inn, s.map = W.map, s.floor = W.floor, s.dir = W.dir;
    s.sound = W.sound, s.battle_active = W.battle_active, s.enc_fewer = W.enc_fewer;
    s.px = W.px, s.py = W.py;
    if (W.mode == MODE_TOWN) s.px = PLACES[W.town].x, s.py = PLACES[W.town].y + 1, s.map = 0;
    s.gold = W.gold, s.steps = W.steps, s.battles = W.battles, s.play_s = W.play_s;
    memcpy(s.chests, W.chests, sizeof(s.chests));
    memcpy(s.items, W.items, sizeof(s.items));
    memcpy(s.hero, W.hero, sizeof(s.hero));
    for (int h = 0; h < NHERO; h++)   /* nobody is saved fallen: they get up with 1 HP */
        if (s.hero[h].hp <= 0) s.hero[h].hp = 1;
    plat_save(&s, sizeof(s));
    W.dirty = false;
    W.save_t = 0;
    plat_log("saved: lamps=%d gold=%lu lv=%d/%d/%d", W.lamps, (unsigned long)W.gold, W.hero[0].lv, W.hero[1].lv,
             W.hero[2].lv);
}

static bool load(void)
{
    save_t s;
    if (!plat_load(&s, sizeof(s)) || s.magic != SAVE_MAGIC) return false;
    W.lamps = s.lamps & 7, W.won = s.won, W.inn = s.inn < NTOWN ? s.inn : 0;
    W.map = s.map <= NDUNGEON ? s.map : 0, W.floor = s.floor, W.dir = s.dir & 3;
    W.sound = s.sound <= 2 ? s.sound : 2, W.battle_active = s.battle_active & 1, W.enc_fewer = s.enc_fewer & 1;
    W.px = W.fx = s.px, W.py = W.fy = s.py, W.mv = 1;
    W.gold = s.gold, W.steps = s.steps, W.battles = s.battles, W.play_s = s.play_s;
    memcpy(W.chests, s.chests, sizeof(W.chests));
    memcpy(W.items, s.items, sizeof(W.items));
    memcpy(W.hero, s.hero, sizeof(W.hero));
    for (int h = 0; h < NHERO; h++) {
        hero_t *x = &W.hero[h];
        if (x->lv < 1 || x->lv > 30) x->lv = 1;
        x->weapon = x->weapon < NTIER ? x->weapon : 0, x->armor = x->armor < NTIER ? x->armor : 0;
        x->hp = (int16_t)clampi(x->hp, 1, hero_max(h, ST_HP));
        x->mp = (int16_t)clampi(x->mp, 0, hero_max(h, ST_MP));
    }
    if (W.map > 0) {
        if (W.floor >= DUNGEON_FLOORS[W.map - 1]) W.floor = 0;
        dungeon_build(W.map - 1, W.floor);
        art_dungeon(W.map - 1);
    }
    if (!tile_walkable(map_tile(W.map, W.px, W.py))) {   /* never wake inside a wall */
        W.map = 0, W.px = W.fx = PLACES[W.inn].x, W.py = W.fy = (int16_t)(PLACES[W.inn].y + 1);
    }
    return true;
}

/* ------------------------------------------------------------------ where */

int zone_here(void)
{
    if (W.map > 0) {
        static const uint8_t Z[NDUNGEON] = {Z_MOSS, Z_TIDE, Z_CINDER, Z_SPIRE};
        return Z[(W.map - 1) & 3];
    }
    int r = ow_region[clampi(W.py, 0, OW_H - 1)][clampi(W.px, 0, OW_W - 1)];
    if (r == 0) {
        int dx = abs(W.px - PLACES[PL_HEARTH].x), dy = abs(W.py - PLACES[PL_HEARTH].y);
        return dx + dy < 14 ? Z_MEADOW : Z_VALE;
    }
    return r == 1 ? Z_COAST : r == 2 ? Z_ASH : Z_SPIRE;
}

static void reset_danger(void) { W.danger = 40 + rndi(41); }

static uint8_t field_song(void)
{
    return W.map > 0 ? SONG_DUNGEON : SONG_FIELD;
}

void go_field(void)
{
    W.mode = MODE_FIELD;
    W.mode_t = 0;
    set_song(field_song());
}

static void wipe_to(int act, int a, int b)
{
    if (W.wipe_dir > 0) return;   /* already closing; while opening, it simply closes again */
    W.wipe_dir = 1;
    W.wipe_act = (uint8_t)act;
    W.wipe_a = (int16_t)a, W.wipe_b = (int16_t)b;
}

/* go to (map, floor); x < 0 means at the stairs up, -2 at the stairs down */
static void go_to(int map, int floor, int x, int y)
{
    W.go_map = (uint8_t)map, W.go_floor = (uint8_t)floor, W.go_x = (int16_t)x, W.go_y = (int16_t)y;
    wipe_to(WA_GO, 0, 0);
}

static void place_name(char *t, int n)
{
    if (W.map == 0) {
        static const char *const R[4] = {"THE VALE", "THE COAST", "THE ASHLANDS", "THE LAKE"};
        int r = ow_region[clampi(W.py, 0, OW_H - 1)][clampi(W.px, 0, OW_W - 1)];
        snprintf(t, n, "%s", R[r & 3]);
    } else {
        snprintf(t, n, "%s %d", PLACES[PL_MOSS + W.map - 1].name, W.floor + 1);
    }
}

/* ------------------------------------------------------------------ the goal (the rim marker) */

/* where to head next, in tiles of the current map; false if nowhere in particular */
bool game_goal(int *gx, int *gy);
bool game_goal(int *gx, int *gy)
{
    if (W.won) return false;
    int next = W.lamps & 1 ? (W.lamps & 2 ? (W.lamps & 4 ? 3 : 2) : 1) : 0;
    if (W.map > 0) {
        int d = W.map - 1;
        bool done = d < 3 ? (W.lamps >> d & 1) : W.won;
        if (done || d != next) { *gx = dg_up.x, *gy = dg_up.y; return true; }
        if (dg_down.x >= 0) { *gx = dg_down.x, *gy = dg_down.y; return true; }
        *gx = dg_altar.x, *gy = dg_altar.y;
        return true;
    }
    *gx = PLACES[PL_MOSS + next].x, *gy = PLACES[PL_MOSS + next].y;
    return true;
}

/* ------------------------------------------------------------------ story */

static void intro(void)
{
    msg_push("Long ago, three\nGreat Lamps kept the\nDusk from the Vale.");
    msg_push("Then the Hollow King\nput them out, and\nthe fog crept in.");
    msg_push("BRAM, SABLE and WREN\nset out from Hearth\nto light them again.");
    msg_push("First: the LEAF LAMP\nin Moss Grotto, in\nthe woods northwest.");
    say("Three Great Lamps kept the Dusk from the Vale. The Hollow King put them out. Light them again.");
}

static void lamp_lit(int d)
{
    W.lamps |= (uint8_t)(1 << d);
    mp_on_lamp_lit(d);
    if (dg_altar.x >= 0 && dg_altar.y >= 0 && dg_altar.x < DG_N && dg_altar.y < DG_N) {
        dg[dg_altar.y][dg_altar.x] = T_ALTAR_LIT;
    }
    sfx(SFX_LAMP);
    char t[MSG_LEN];
    snprintf(t, sizeof(t), "The %s\nburns again!", LAMP_NAMES[d]);
    msg_push(t);
    msg_push("Far away, a wall of\nDusk burns off like\nmorning mist.");
    static const char *const NEXT[3] = {
        "Brinewick lies past\nthe east bridge.\nThen: the Tide Caves.",
        "The road north of\nBrinewick is open.\nOn to Emberford!",
        "The bridge to the\nHollow Spire is\nopen. End this.",
    };
    msg_push(NEXT[d]);
    say(t);
    W.dirty = true;
}

static void altar(void)
{
    int d = W.map - 1;
    bool lit = d < 3 ? (W.lamps >> d & 1) : W.won;
    if (lit) {
        msg_push(d < 3 ? "The lamp burns warm\nand bright." : "Only quiet now.");
        return;
    }
    static const char *const WAKE[NDUNGEON] = {
        "A cold lamp. Mud\nbubbles... BOGMAW\nrises from the bog!",
        "A cold lamp. The\nwater heaves... the\nBRINE HULK wakes!",
        "A cold lamp. Ash\nstirs... the ASH\nDRAKE spreads wings!",
        "A throne of shadow.\nThe HOLLOW KING\nturns to face you.",
    };
    msg_push(WAKE[d & 3]);
    if (d == 3) msg_push("\"Little lights. I\nwill snuff you as I\nsnuffed the rest.\"");
    s_foes[0] = (uint8_t)dungeon_boss(d), s_nfoe = 1, s_boss = true;
    W.msg_after = AFTER_BOSS;
}

static void spring(void)
{
    heal_all();
    sfx(SFX_HEAL);
    game_save();
    msg_push("A clear spring. All\nare healed, and the\njourney is saved.");
}

static void open_chest(int x, int y)
{
    int d = W.map - 1, k = (dg_chest[0].x == x && dg_chest[0].y == y) ? 0 : 1;
    W.chests[d] |= (uint16_t)(1 << (W.floor * 2 + k));
    dg[y][x] = T_CHEST_OPEN;
    sfx(SFX_CHEST);
    chest_t c = chest_contents(d, W.floor, k);
    char t[MSG_LEN];
    if (c.kind == 0) {
        W.items[c.what] = (uint8_t)clampi(W.items[c.what] + c.n, 0, 99);
        if (c.n > 1) snprintf(t, sizeof(t), "Found %d x\n%s!", c.n, ITEMS[c.what].name);
        else snprintf(t, sizeof(t), "Found an\n%s!", ITEMS[c.what].name);
    } else if (c.kind == 1) {
        W.gold += c.n * 10u;
        snprintf(t, sizeof(t), "Found %d gold!", c.n * 10);
    } else {
        int h = c.what / 2, slot = c.what & 1;
        if (slot == EQ_WEAPON) W.hero[h].weapon = NTIER - 1;
        else W.hero[h].armor = NTIER - 1;
        snprintf(t, sizeof(t), "Found the %s!\n%s wears it.", EQUIP[h][slot][NTIER - 1].name, CLASSES[h].name);
    }
    msg_push(t);
    W.dirty = true;
}

/* ------------------------------------------------------------------ battles */

static void encounter(void)
{
    const group_t *g = zone_group(zone_here());
    s_nfoe = 0;
    for (int i = 0; i < MAXFOE; i++)
        if (g->e[i] < E_COUNT) s_foes[s_nfoe++] = g->e[i];
    if (!s_nfoe) return;
    s_boss = false;
    sfx(SFX_ENCOUNTER);
    wipe_to(WA_BATTLE, 0, 0);
}

void game_battle_over(int result, uint32_t exp, uint32_t gold, int drop)
{
    char t[MSG_LEN];
    W.battles++;
    W.dirty = true;
    if (result == 2) {   /* fled */
        wipe_to(WA_FIELD, 0, 0);
        return;
    }
    if (result == 1) {
        W.defeats++;
        set_song(SONG_FADE);
        msg_push("The light fades...");
        W.msg_after = AFTER_WAKE;
        say("The light fades.");
        return;
    }
    set_song(SONG_VICTORY);
    W.gold += gold;
    snprintf(t, sizeof(t), "Victory!\n%lu EXP, %lu gold.", (unsigned long)exp, (unsigned long)gold);
    msg_push(t);
    if (drop >= 0 && drop < IT_COUNT) {
        W.items[drop] = (uint8_t)clampi(W.items[drop] + 1, 0, 99);
        snprintf(t, sizeof(t), "The foe dropped\na %s.", ITEMS[drop].name);
        msg_push(t);
    }
    give_exp(exp, NULL, 0);
    W.msg_after = AFTER_FIELD;
    if (s_boss && W.map > 0 && dg_altar.x >= 0) {
        int d = W.map - 1;
        if (d == 3) {
            W.won = 1;
            msg_push("The Hollow King\ncrumbles into the\nfirst light of dawn.");
            W.msg_after = AFTER_END;
            say("The Hollow King crumbles into the first light of dawn.");
        } else if (d >= 0 && d < 3 && !(W.lamps & (1 << d))) {
            lamp_lit(d);
            W.msg_after = AFTER_LAMP;
        }
    }
}

/* ------------------------------------------------------------------ walking */

static void enter_town(int t)
{
    W.town = (uint8_t)t;
    wipe_to(WA_TOWN_IN, t, 0);
}

static void arrive(void)
{
    W.steps++;
    W.dirty = true;
    int t = map_tile(W.map, W.px, W.py);
    if (W.map == 0) {
        for (int p = 0; p < PL_COUNT; p++) {
            if (PLACES[p].x != W.px || PLACES[p].y != W.py) continue;
            if (p < NTOWN) enter_town(p);
            else go_to(1 + p - PL_MOSS, 0, -1, 0);
            return;
        }
    } else {
        if (t == T_UP) {
            if (W.floor == 0) {
                const place_t *pl = &PLACES[PL_MOSS + W.map - 1];
                go_to(0, 0, pl->x, pl->y + 1);
            } else {
                go_to(W.map, W.floor - 1, -2, 0);
            }
            sfx(SFX_STAIRS);
            return;
        }
        if (t == T_DOWN) {
            go_to(W.map, W.floor + 1, -1, 0);
            sfx(SFX_STAIRS);
            return;
        }
    }
    for (int h = 0; h < NHERO; h++)   /* poison bites as you walk, but never fells */
        if (W.hero[h].poison && W.hero[h].hp > 1 && (W.steps & 1)) W.hero[h].hp--;
    if (W.enc_off) return;
    int c = tile_danger(t);
    if (W.enc_fewer) c = (c + 1) / 2;
    W.danger -= c;
    if (W.danger <= 0 && c > 0) encounter();
}

static void try_step(int dir)
{
    W.dir = (uint8_t)dir;
    int nx = W.px + DX[dir], ny = W.py + DY[dir], t = map_tile(W.map, nx, ny);
    if (tile_walkable(t)) {
        W.fx = W.px, W.fy = W.py;
        W.px = (int16_t)nx, W.py = (int16_t)ny;
        W.mv = 0;
        W.step_frame ^= 1;
        return;
    }
    if (W.map > 0 && t == T_CHEST) { open_chest(nx, ny); return; }
    if (W.map > 0 && (t == T_ALTAR || t == T_ALTAR_LIT)) { altar(); return; }
    if (W.map > 0 && t == T_SPRING) { spring(); return; }
    if (W.t - W.bump_t > 0.4f) {
        W.bump_t = W.t;
        if (t >= T_DUSK1 && t <= T_DUSK3) msg_push("A wall of Dusk. Cold\nfog that no blade\ncan cut.");
        else sfx(SFX_BUMP);
    }
}

/* the way the finger points, or -1 */
static int want_dir(void)
{
    if (!W.touch) return -1;
    float dx = W.tx - LC, dy = W.ty - LC;
    if (dx * dx + dy * dy < 10 * 10) return -1;
    if (fabsf(dx) > fabsf(dy)) return dx > 0 ? DIR_RIGHT : DIR_LEFT;
    return dy > 0 ? DIR_DOWN : DIR_UP;
}

static void field_step(float dt)
{
    if (W.msg_n || W.wipe_dir) return;
    int want = want_dir();
    float speed = W.boot ? RUN_TPS : WALK_TPS;
    if (W.mv < 1) {
        W.mv += dt * speed;
        if (W.mv < 1) return;
        float over = W.mv - 1;
        W.mv = 1;
        arrive();
        if (W.mode != MODE_FIELD || W.msg_n || W.wipe_dir) return;
        if (want >= 0) {
            try_step(want);
            if (W.mv < 1) W.mv = fminf(over, 0.5f);
        }
        return;
    }
    if (want >= 0) try_step(want);
}

/* ------------------------------------------------------------------ towns */

static int town_progress(void)
{
    int n = (W.lamps & 1) + (W.lamps >> 1 & 1) + (W.lamps >> 2 & 1);
    return n > 2 ? 2 : n;
}

static void town_tap(int row)
{
    const town_t *T = &TOWNS[W.town];
    char t[MSG_LEN];
    W.banner_t = 0;   /* the town's name banner would sit over the buttons */
    if (W.town_page == TOWN_MAIN) {
        switch (row) {
        case 0:   /* the inn */
            if (W.gold < T->inn) {
                snprintf(t, sizeof(t), "A night is %d gold.\nYou have %lu.", T->inn, (unsigned long)W.gold);
                msg_push(t);
                sfx(SFX_BACK);
                break;
            }
            W.gold -= T->inn;
            heal_all();
            W.inn = W.town;
            set_song(SONG_INN);
            W.inn_t = 6.5f;
            game_save();
            msg_push("You rest at the inn.\nAll are healed.\n(Your path is saved.)");
            break;
        case 1: W.town_page = TOWN_SHOP_GEAR, W.shop_hero = 0; sfx(SFX_OK); break;
        case 2: {
            const char *line = T->talk[town_progress()][W.talk_i % 3];
            W.talk_i++;
            msg_push(line ? line : "...");
            sfx(SFX_OK);
            break;
        }
        case 3: wipe_to(WA_TOWN_OUT, 0, 0); sfx(SFX_BACK); break;
        }
        return;
    }
    if (W.town_page == TOWN_SHOP_GEAR) {
        int h = W.shop_hero % NHERO;
        if (row == 0 || row == 1) {
            int tier = T->tier, slot = row;
            uint8_t *have = slot == EQ_WEAPON ? &W.hero[h].weapon : &W.hero[h].armor;
            const equip_t *e = &EQUIP[h][slot][tier];
            if (*have >= tier) { banner("ALREADY BETTER", 1.2f); sfx(SFX_BACK); return; }
            if (W.gold < e->price) { banner("NOT ENOUGH GOLD", 1.2f); sfx(SFX_BACK); return; }
            W.gold -= e->price;
            *have = (uint8_t)tier;
            snprintf(t, sizeof(t), "%s: %s", CLASSES[h].name, e->name);
            banner(t, 1.6f);
            sfx(SFX_BUY);
            W.dirty = true;
        } else if (row == 2) {
            W.shop_hero = (uint8_t)((h + 1) % NHERO);
            sfx(SFX_TICK);
        } else if (row == 3) {
            W.town_page = TOWN_SHOP_ITEMS;
            sfx(SFX_OK);
        } else if (row == 4) {
            W.town_page = TOWN_MAIN;
            sfx(SFX_BACK);
        }
        return;
    }
    if (row >= 0 && row < IT_COUNT) {
        if (W.gold < ITEMS[row].price) { banner("NOT ENOUGH GOLD", 1.2f); sfx(SFX_BACK); return; }
        if (W.items[row] >= 99) { banner("CAN'T CARRY MORE", 1.2f); return; }
        W.gold -= ITEMS[row].price;
        W.items[row]++;
        snprintf(t, sizeof(t), "%s  x%d", ITEMS[row].name, W.items[row]);
        banner(t, 1.2f);
        sfx(SFX_BUY);
        W.dirty = true;
    } else if (row == IT_COUNT) {
        W.town_page = TOWN_SHOP_GEAR;
        sfx(SFX_BACK);
    }
}

/* ------------------------------------------------------------------ the menu */

static void open_menu(int from)
{
    W.menu_from = (uint8_t)from;
    W.mode = MODE_MENU;
    W.menu = MENU_MAIN;
    W.menu_anim = 0;
    W.menu_hero = 255;
    W.banner_t = 0;
    sfx(SFX_OK);
}

static void close_menu(void)
{
    W.mode = W.menu_from;
    if (W.mode == MODE_MENU || W.mode == MODE_DARK) W.mode = MODE_FIELD;
    sfx(SFX_BACK);
}

static void help_open(int page)
{
    W.menu = MENU_HELP;
    W.help_page = (uint8_t)page;
    plat_hush();
    say(HELP[page % HELP_PAGES].say);
}

/* the healing spells Wren can cast outside a fight */
static int field_spells(uint8_t *out)
{
    static const uint8_t S[4] = {SP_MEND, SP_CLEANSE, SP_HYMN, SP_REKINDLE};
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (hero_knows(HERO_WREN, S[i])) out[n++] = S[i];
    return n;
}
int game_field_spells(uint8_t *out);
int game_field_spells(uint8_t *out) { return field_spells(out); }

static bool use_on(int kind, int power, bool mp, int h)
{
    hero_t *x = &W.hero[h];
    switch (kind) {
    case SK_HEAL:
        if (x->hp <= 0 || x->hp >= hero_max(h, ST_HP)) return false;
        x->hp = (int16_t)clampi(x->hp + power, 0, hero_max(h, ST_HP));
        return true;
    case SK_MAGIC:   /* MANA DEW */
        if (!mp || x->hp <= 0 || x->mp >= hero_max(h, ST_MP)) return false;
        x->mp = (int16_t)clampi(x->mp + power, 0, hero_max(h, ST_MP));
        return true;
    case SK_REVIVE:
        if (x->hp > 0) return false;
        x->hp = (int16_t)gfx_maxi(1, hero_max(h, ST_HP) * power / 100);
        return true;
    case SK_CURE:
        if (!x->poison || x->hp <= 0) return false;
        x->poison = 0;
        return true;
    }
    return false;
}

static int heal_amount(int spell)
{
    return SPELLS[spell].power + hero_stat(HERO_WREN, ST_MAG) * 3 / 2;
}

/* MENU_PICK: an item (menu_ret == MENU_ITEMS) or a spell on hero h */
static void pick_hero(int h)
{
    char t[MSG_LEN];
    if (W.menu_ret == MENU_ITEMS) {
        int i = W.menu_item;
        if (!W.items[i]) return;
        if (!use_on(ITEMS[i].kind, ITEMS[i].power, i == IT_DEW, h)) { sfx(SFX_BACK); banner("NO EFFECT", 1.0f); return; }
        W.items[i]--;
        sfx(i == IT_FEATHER ? SFX_HOLY : SFX_HEAL);
        snprintf(t, sizeof(t), "%s: %s", CLASSES[h].name, ITEMS[i].name);
        banner(t, 1.2f);
        if (!W.items[i]) W.menu = MENU_ITEMS;
    } else {
        int s = W.menu_spell;
        hero_t *w = &W.hero[HERO_WREN];
        if (w->hp <= 0) { banner("WREN IS DOWN", 1.2f); sfx(SFX_BACK); return; }
        if (w->mp < SPELLS[s].mp) { banner("NOT ENOUGH MP", 1.2f); sfx(SFX_BACK); return; }
        int pw = SPELLS[s].kind == SK_REVIVE ? SPELLS[s].power : heal_amount(s);
        if (!use_on(SPELLS[s].kind, pw, false, h)) { sfx(SFX_BACK); banner("NO EFFECT", 1.0f); return; }
        w->mp = (int16_t)(w->mp - SPELLS[s].mp);
        sfx(SFX_HEAL);
        snprintf(t, sizeof(t), "%s: %s", SPELLS[s].name, CLASSES[h].name);
        banner(t, 1.2f);
    }
    W.dirty = true;
}

static void menu_tap(float x, float y)
{
    switch (W.menu) {
    case MENU_MAIN: {
        int i = grid_cell(x, y, 8);
        if (i < 0 && y >= 129 && y <= 148 && fabsf(x - LC) <= 52) {
            W.menu = MENU_MP;
            sfx(SFX_OK);
            break;
        }
        bool fight = W.menu_from == MODE_BATTLE, title = W.menu_from == MODE_TITLE;
        switch (i) {
        case 0: close_menu(); break;
        case 1: W.menu = MENU_PARTY, W.menu_hero = 255; sfx(SFX_OK); break;
        case 2: if (!fight && !title) { W.menu = MENU_ITEMS; sfx(SFX_OK); } else sfx(SFX_BACK); break;
        case 3: if (!fight && !title) { W.menu = MENU_CAST; sfx(SFX_OK); } else sfx(SFX_BACK); break;
        case 4: W.menu = MENU_MAP; sfx(SFX_OK); break;
        case 5: help_open(0); sfx(SFX_OK); break;
        case 6: W.menu = MENU_SET; sfx(SFX_OK); break;
        case 7:
            if (title) { sfx(SFX_BACK); break; }
            game_save();
            banner("SAVED", 1.2f);
            sfx(SFX_OK);
            break;
        }
        break;
    }
    case MENU_PARTY:
        if (W.menu_hero < NHERO) { W.menu_hero = 255; sfx(SFX_BACK); break; }
        if (y > 28 && y < 124) { W.menu_hero = (uint8_t)clampi((int)((y - 28) / 32), 0, 2); sfx(SFX_OK); }
        else { W.menu = MENU_MAIN; sfx(SFX_BACK); }
        break;
    case MENU_ITEMS: {
        int r = big_row(x, y, IT_COUNT + 1);
        if (r == IT_COUNT || r < 0) { W.menu = MENU_MAIN; sfx(SFX_BACK); break; }
        if (!W.items[r]) { sfx(SFX_BACK); break; }
        W.menu_item = (uint8_t)r, W.menu_ret = MENU_ITEMS, W.menu = MENU_PICK;
        sfx(SFX_OK);
        break;
    }
    case MENU_CAST: {
        uint8_t sp[4];
        int n = field_spells(sp), r = big_row(x, y, n + 1);
        if (r == n || r < 0) { W.menu = MENU_MAIN; sfx(SFX_BACK); break; }
        int s = sp[r];
        if (SPELLS[s].target == TG_ALLIES) {   /* HYMN: everyone at once */
            hero_t *w = &W.hero[HERO_WREN];
            if (w->hp <= 0 || w->mp < SPELLS[s].mp) { banner(w->hp <= 0 ? "WREN IS DOWN" : "NOT ENOUGH MP", 1.2f); sfx(SFX_BACK); break; }
            bool any = false;
            for (int h = 0; h < NHERO; h++) any |= use_on(SK_HEAL, heal_amount(s), false, h);
            if (any) { w->mp = (int16_t)(w->mp - SPELLS[s].mp); sfx(SFX_HEAL); banner("HYMN", 1.0f); }
            else { sfx(SFX_BACK); banner("NO EFFECT", 1.0f); }
            break;
        }
        W.menu_spell = (uint8_t)s, W.menu_ret = MENU_CAST, W.menu = MENU_PICK;
        sfx(SFX_OK);
        break;
    }
    case MENU_PICK: {
        int r = big_row(x, y, NHERO + 1);
        if (r == NHERO || r < 0) { W.menu = W.menu_ret; sfx(SFX_BACK); break; }
        pick_hero(r);
        break;
    }
    case MENU_MAP: W.menu = MENU_MAIN; sfx(SFX_BACK); break;
    case MENU_HELP:
        if (W.help_page + 1 < HELP_PAGES) help_open(W.help_page + 1);
        else { W.menu = MENU_MAIN; plat_hush(); }
        sfx(SFX_TICK);
        break;
    case MENU_SET: {
        int r = big_row(x, y, 5);
        if (r == 0) { W.sound = (uint8_t)((W.sound + 2) % 3); plat_set_volume_mode(W.sound); }
        else if (r == 1) W.battle_active ^= 1;
        else if (r == 2) W.enc_fewer ^= 1;
        else if (r == 3) { W.menu = MENU_MP; sfx(SFX_OK); break; }
        else if (r == 4 && x < LC) { game_save(); sfx(SFX_OK); plat_open_library(); break; }
        else { W.menu = MENU_MAIN; sfx(SFX_BACK); break; }
        W.dirty = true;
        sfx(SFX_TICK);
        break;
    }
    case MENU_MP: {
        int r = big_row(x, y, 5);
        if (W.mp.linked) {
            if (r == 0) close_menu();
            else if (r == 1) mp_warp_to_peer();
            else if (r == 2) {
                if (W.mp.peer_valid && W.mp.in_battle && W.menu_from != MODE_BATTLE) mp_join_fight();
                else mp_send_tonic();
            } else if (r == 3) { mp_stop(); sfx(SFX_BACK); }
            else if (r == 4 || r < 0) { W.menu = MENU_MAIN; sfx(SFX_BACK); }
        } else {
            if (r == 0) { if (W.mp.state != PLAT_MP_AUTO) mp_auto(); sfx(SFX_OK); }
            else if (r == 1) { if (W.mp.state != PLAT_MP_HOSTING) mp_start(true); sfx(SFX_OK); }
            else if (r == 2) { if (W.mp.state != PLAT_MP_SCANNING && W.mp.state != PLAT_MP_CONNECTING) mp_start(false); sfx(SFX_OK); }
            else if (r == 3) { mp_stop(); sfx(SFX_BACK); }
            else if (r == 4 || r < 0) { W.menu = MENU_MAIN; sfx(SFX_BACK); }
        }
        break;
    }
    }
}

static void menu_boot(void)
{
    if (W.menu == MENU_MAIN) close_menu();
    else if (W.menu == MENU_HELP) menu_tap(LC, LC);
    else if (W.menu == MENU_PICK) { W.menu = W.menu_ret; sfx(SFX_BACK); }
    else if (W.menu == MENU_PARTY && W.menu_hero < NHERO) { W.menu_hero = 255; sfx(SFX_BACK); }
    else { W.menu = MENU_MAIN; sfx(SFX_BACK); }
}

/* ------------------------------------------------------------------ the title and the end */

static void start_new(void)
{
    new_party();
    W.wipe = 0, W.wipe_dir = 0;
    W.map = 0;
    reset_danger();
    go_field();
    intro();
    game_save();
}

static void title_tap(float x, float y)
{
    if (!s_had_save) { start_new(); return; }
    int r = big_row(x, y - 64, 2);   /* the title's two buttons sit lower */
    if (r == 0) {
        W.title_sure = 0;
        reset_danger();
        go_field();
        char t[32];
        place_name(t, sizeof(t));
        banner(t, 2.0f);
        sfx(SFX_OK);
    } else if (r == 1) {
        if (!W.title_sure) { W.title_sure = 1; sfx(SFX_TICK); return; }
        W.title_sure = 0;
        start_new();
    }
}

static void to_title(void)
{
    W.mode = MODE_TITLE;
    W.mode_t = 0;
    W.title_sure = 0;
    s_had_save = true;
    set_song(SONG_TITLE);
}

/* ------------------------------------------------------------------ the text box */

static void after(int what)
{
    switch (what) {
    case AFTER_BOSS: sfx(SFX_ENCOUNTER); wipe_to(WA_BATTLE, 0, 0); break;
    case AFTER_FIELD: wipe_to(WA_FIELD, 0, 0); break;
    case AFTER_LAMP: wipe_to(WA_FIELD, 0, 0); game_save(); break;
    case AFTER_WAKE: wipe_to(WA_WAKE, 0, 0); break;
    case AFTER_END: wipe_to(WA_END, 0, 0); break;
    default: break;
    }
}

static void msg_next(void)
{
    if (!W.msg_n || W.msg_t < 0.15f) return;
    memmove(W.msg[0], W.msg[1], sizeof(W.msg[0]) * (MSG_MAX - 1));
    W.msg_n--;
    W.msg_t = 0;
    sfx(SFX_TICK);
    if (!W.msg_n) {
        int a = W.msg_after;
        W.msg_after = AFTER_NONE;
        after(a);
    }
}

/* ------------------------------------------------------------------ scene changes */

static void do_wipe_act(void)
{
    switch (W.wipe_act) {
    case WA_BATTLE:
        W.mode = MODE_BATTLE;
        W.mode_t = 0;
        set_song(s_boss ? SONG_BOSS : SONG_BATTLE);
        battle_start(s_foes, s_nfoe, s_boss);
        break;
    case WA_FIELD:
        reset_danger();
        go_field();
        break;
    case WA_TOWN_IN:
        W.mode = MODE_TOWN;
        W.mode_t = 0;
        W.town_page = TOWN_MAIN;
        set_song(SONG_TOWN);
        {
            char t[32];
            snprintf(t, sizeof(t), "%s", TOWNS[W.town].name);
            banner(t, 1.6f);
        }
        break;
    case WA_TOWN_OUT:
        reset_danger();
        go_field();
        break;
    case WA_GO: {
        int map = W.go_map, fl = W.go_floor;
        W.map = (uint8_t)map, W.floor = (uint8_t)fl;
        if (map > 0) {
            dungeon_build(map - 1, fl);
            art_dungeon(map - 1);
            pt_t p = W.go_x == -2 ? dg_down : dg_up;
            W.px = p.x, W.py = p.y;
            if (W.go_x >= 0 && tile_walkable(map_tile(map, W.go_x, W.go_y))) {
                W.px = W.go_x, W.py = W.go_y;
            }
        } else {
            W.px = W.go_x, W.py = W.go_y;
        }
        W.fx = W.px, W.fy = W.py, W.mv = 1;
        reset_danger();
        go_field();
        char t[32];
        place_name(t, sizeof(t));
        banner(t, 1.8f);
        break;
    }
    case WA_WAKE: {
        W.gold /= 2;
        heal_all();
        W.map = 0, W.floor = 0;
        W.px = W.fx = PLACES[W.inn].x, W.py = W.fy = (int16_t)(PLACES[W.inn].y + 1), W.mv = 1;
        W.dir = DIR_DOWN;
        reset_danger();
        go_field();
        char t[MSG_LEN];
        snprintf(t, sizeof(t), "You wake at the inn\nin %s. Half your\ngold is gone.", TOWNS[W.inn].name);
        msg_push(t);
        game_save();
        break;
    }
    case WA_END:
        W.mode = MODE_END;
        W.mode_t = 0;
        W.end_t = 0;
        set_song(SONG_DAWN);
        W.map = 0, W.floor = 0;
        W.px = W.fx = PLACES[PL_HEARTH].x, W.py = W.fy = (int16_t)(PLACES[PL_HEARTH].y + 1), W.mv = 1;
        game_save();
        break;
    case WA_TITLE: to_title(); break;
    }
}

void game_mp_warp(int map, int floor, int tx, int ty)
{
    if (W.mode == MODE_MENU) W.mode = MODE_FIELD;
    if (W.mode == MODE_TITLE) { reset_danger(); go_field(); }
    go_to(map, floor, tx, ty);
}

void game_mp_join_battle(const uint8_t *foes, int n, bool boss)
{
    if (n <= 0) return;
    if (n > MAXFOE) n = MAXFOE;
    if (W.mode == MODE_MENU) W.mode = MODE_FIELD;
    if (W.mode == MODE_TITLE) { reset_danger(); go_field(); }
    for (int i = 0; i < n; i++) s_foes[i] = foes[i];
    s_nfoe = n;
    s_boss = boss;
    wipe_to(WA_BATTLE, 0, 0);
}

/* ------------------------------------------------------------------ input */

static void go_dark(void)
{
    /* finish a scene change first: left running, it would switch the mode behind the dark screen
     * (lighting it again, or starting a fight nobody is watching) */
    if (W.wipe_dir > 0) W.wipe = 1, W.wipe_dir = -1, do_wipe_act();
    W.wipe = 0, W.wipe_dir = 0;
    if (W.mode != MODE_MENU && W.mode != MODE_DARK) W.menu_from = W.mode;
    if (W.mode != MODE_TITLE && W.mode != MODE_END) game_save();
    mp_stop();
    W.mode = MODE_DARK;
    plat_hush();
    plat_log("saved; dark");
}

static void wake(void)
{
    open_menu(W.menu_from == MODE_DARK || W.menu_from == MODE_MENU ? MODE_FIELD : W.menu_from);
}

static void tap(float x, float y)
{
    if (W.wipe_dir) return;
    if (W.mode == MODE_MENU) { menu_tap(x, y); return; }
    if (W.msg_n) { msg_next(); return; }
    switch (W.mode) {
    case MODE_TITLE: title_tap(x, y); break;
    case MODE_TOWN: {
        int rows = W.town_page == TOWN_MAIN ? 4 : 5;
        int r = big_row(x, y, rows);
        if (r >= 0) town_tap(r);
        break;
    }
    case MODE_BATTLE: battle_tap(x, y); break;
    case MODE_END: if (W.mode_t > 8) wipe_to(WA_TITLE, 0, 0); break;
    default: break;
    }
}

static void boot_tap(void)
{
    if (W.wipe_dir) return;
    if (W.mode == MODE_MENU) { menu_boot(); return; }
    if (W.msg_n) { msg_next(); return; }
    switch (W.mode) {
    case MODE_TITLE: title_tap(LC, s_had_save ? BIG_Y0 + 64 + 5 : LC); break;
    case MODE_FIELD: {
        char t[32];
        place_name(t, sizeof(t));
        banner(t, 1.5f);
        if (W.mp.linked) mp_wave();
        break;
    }
    case MODE_TOWN:
        if (W.town_page == TOWN_MAIN) town_tap(3);
        else W.town_page = W.town_page == TOWN_SHOP_ITEMS ? TOWN_SHOP_GEAR : TOWN_MAIN, sfx(SFX_BACK);
        break;
    case MODE_BATTLE: battle_boot(false); break;
    case MODE_END: if (W.mode_t > 8) wipe_to(WA_TITLE, 0, 0); break;
    default: break;
    }
}

static void handle(const game_ev_t *e)
{
    switch (e->type) {
    case EV_TOUCH_DOWN:
        W.touch = true, W.touch_moved = false;
        W.tx = e->x, W.ty = e->y, W.tx0 = e->x, W.ty0 = e->y, W.touch_t0 = W.t;
        if (W.mode == MODE_DARK) wake(), W.touch_moved = true;   /* the waking touch is not a tap */
        break;
    case EV_TOUCH_MOVE:
        W.tx = e->x, W.ty = e->y;
        if (fabsf(e->x - W.tx0) + fabsf(e->y - W.ty0) > 6) W.touch_moved = true;
        break;
    case EV_TOUCH_UP: {
        bool tapped = W.touch && !W.touch_moved && W.t - W.touch_t0 < 0.35f;
        W.touch = false;
        if (tapped && W.mode != MODE_FIELD) tap(e->x, e->y);
        else if (tapped && W.msg_n && !W.wipe_dir) msg_next();
        break;
    }
    case EV_BOOT_DOWN:
        W.boot = true, W.boot_t0 = W.t, W.boot_long = false;
        if (W.mode == MODE_DARK) wake(), W.boot_long = true;   /* nor the waking press */
        break;
    case EV_BOOT_UP: {
        bool tapped = W.boot && !W.boot_long && W.t - W.boot_t0 < 0.4f;
        W.boot = false;
        if (tapped) boot_tap();
        break;
    }
    case EV_PWR_TAP:
        if (W.mode == MODE_MENU) close_menu();
        else if (W.mode == MODE_DARK) wake();
        else if (!W.wipe_dir) open_menu(W.mode);
        break;
    case EV_PWR_HOLD:
        if (W.mode != MODE_TITLE) game_save();
        mp_stop();
        plat_hush();
        plat_open_library();
        go_dark();
        break;
    case EV_SET:
        switch (e->a) {
        case SET_GOLD: W.gold = (uint32_t)(e->b < 0 ? 0 : e->b); break;
        case SET_LEVEL:
            for (int h = 0; h < NHERO; h++) {
                W.hero[h].lv = (uint8_t)clampi(e->b, 1, 30);
                W.hero[h].exp = exp_for_level(W.hero[h].lv);
            }
            heal_all();
            break;
        case SET_LAMPS: W.lamps = (uint8_t)(e->b & 7); break;
        case SET_MAP:   /* the overworld: by Hearth's door; a dungeon floor: at its stairs up */
            if (e->b / 10 == 0) go_to(0, 0, PLACES[PL_HEARTH].x, PLACES[PL_HEARTH].y + 1);
            else go_to(clampi(e->b / 10, 0, NDUNGEON), e->b % 10, -1, 0);
            break;
        case SET_HEAL: heal_all(); break;
        case SET_SOUND: W.sound = (uint8_t)clampi(e->b, 0, 2); plat_set_volume_mode(W.sound); break;
        case SET_ENC: W.enc_off = e->b == 0; break;
        case SET_BATTLE: {   /* start a fight with enemy b (or the zone's if b < 0) */
            if (W.mode != MODE_FIELD) break;
            if (e->b < 0 || e->b >= E_COUNT) { encounter(); break; }
            s_foes[0] = (uint8_t)e->b, s_nfoe = 1, s_boss = e->b == E_BOGMAW || e->b == E_HULK || e->b == E_DRAKE || e->b == E_KING;
            wipe_to(WA_BATTLE, 0, 0);
            break;
        }
        case SET_WIPE: new_party(); game_save(); break;
        case SET_GOD: W.god = e->b != 0; break;
        case SET_ITEMS: for (int i = 0; i < IT_COUNT; i++) W.items[i] = (uint8_t)clampi(e->b, 0, 99); break;
        case SET_AUTO: W.autob = e->b != 0; break;
        case SET_GEAR:   /* everyone's weapon and armour to tier b */
            for (int h = 0; h < NHERO; h++) W.hero[h].weapon = W.hero[h].armor = (uint8_t)clampi(e->b, 0, NTIER - 1);
            heal_all();
            break;
        }
        break;
    case EV_WARP:
        if (W.mode == MODE_TITLE) { reset_danger(); go_field(); }
        if (tile_walkable(map_tile(W.map, e->a, e->b))) {
            W.px = W.fx = e->a, W.py = W.fy = e->b, W.mv = 1;
        }
        break;
    case EV_MP:
        switch (e->a) {
        case MP_CMD_OFF: mp_stop(); break;
        case MP_CMD_HOST: mp_start(true); break;
        case MP_CMD_JOIN: mp_start(false); break;
        case MP_CMD_AUTO: mp_auto(); break;
        case MP_CMD_WARP: mp_warp_to_peer(); break;
        case MP_CMD_TONIC: mp_send_tonic(); break;
        case MP_CMD_FIGHT: mp_join_fight(); break;
        case MP_CMD_WAVE: mp_wave(); break;
        }
        break;
    }
}

/* ------------------------------------------------------------------ the loop */

static void step(float dt)
{
    W.t += dt;
    W.mode_t += dt;
    if (W.msg_n) W.msg_t += dt;
    if (W.banner_t > 0) W.banner_t -= dt;
    if (W.mode == MODE_MENU && W.menu_anim < 1) W.menu_anim = fminf(1, W.menu_anim + dt / 0.16f);
    if (W.inn_t > 0 && (W.inn_t -= dt) <= 0 && W.song == SONG_INN) {
        int m = W.mode == MODE_MENU || W.mode == MODE_DARK ? W.menu_from : W.mode;
        set_song(m == MODE_TOWN ? SONG_TOWN : field_song());
    }
    /* BOOT held: in a fight it switches AUTO; in the field it runs (see field_step) */
    if (W.boot && !W.boot_long && W.t - W.boot_t0 > 0.6f) {
        W.boot_long = true;
        if (W.mode == MODE_BATTLE && !W.msg_n) battle_boot(true);
    }
    if (W.wipe_dir > 0) {
        W.wipe += dt / WIPE_S;
        if (W.wipe >= 1) {
            W.wipe = 1;
            W.wipe_dir = -1;
            do_wipe_act();
        }
    } else if (W.wipe_dir < 0) {
        W.wipe -= dt / WIPE_S;
        if (W.wipe <= 0) W.wipe = 0, W.wipe_dir = 0;
    }
    if (W.mode == MODE_FIELD || W.mode == MODE_BATTLE || W.mode == MODE_TOWN || W.mode == MODE_MENU) W.play_s += dt;
    switch (W.mode) {
    case MODE_FIELD:
        field_step(dt);
        W.save_t += dt;
        if (W.dirty && W.save_t > 90 && !W.msg_n && W.mv >= 1) game_save();
        break;
    case MODE_BATTLE:
        if (!W.msg_n && W.wipe_dir <= 0) battle_step(dt);
        break;
    case MODE_END:
        W.end_t += dt;
        if (W.end_t > 75 && !W.wipe_dir) wipe_to(WA_TITLE, 0, 0);
        break;
    default: break;
    }
    if (W.mode != MODE_DARK) mp_tick(dt);
}

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    gfx_init();
    world_init();
    art_init();
    W.sound = 2;
    new_party();
    s_had_save = load();
    W.mode = MODE_TITLE;
    W.msg_after = AFTER_NONE;
    set_song(SONG_TITLE);
    reset_danger();
    plat_set_volume_mode(W.sound);
    mp_init();
    plat_log("lamplight: %s, lamps=%d", s_had_save ? "save found" : "new game", W.lamps);
}

bool game_has_save(void);
bool game_has_save(void) { return s_had_save; }

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)t, (void)m;
    game_ev_t e;
    while (pop(&e)) handle(&e);
    if (dt > 0.1f) dt = 0.1f;
    s_acc += dt;
    int n = 0;
    while (s_acc >= STEP && n < 6) {
        step(STEP);
        s_acc -= STEP;
        n++;
    }
    if (n == 6) s_acc = 0;
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }

int game_frame_ms(void)
{
    if (W.mode == MODE_DARK) return 50;
    if (W.wipe_dir) return 16;
    switch (W.mode) {
    case MODE_FIELD: return W.mv < 1 || W.touch || mp_peer_animating() ? 16 : 33;
    case MODE_BATTLE: return battle_frame_ms();
    case MODE_MENU: return W.menu_anim < 1 ? 16 : W.menu == MENU_MP ? 33 : 50;
    case MODE_TOWN: return 33;
    default: return 33;
    }
}

uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 220; }

void game_sound(game_sound_t *s)
{
    s->song = W.song;
    s->paused = W.mode == MODE_DARK;
}

void game_status(char *buf, int n)
{
    static const char *const MODES[] = {"title", "field", "town", "battle", "menu", "dark", "end"};
    static const char *const MENUS[] = {"main", "party", "items", "map", "help", "settings", "pick", "cast", "mp"};
    char bs[96] = "";
    if (W.mode == MODE_BATTLE || (W.mode == MODE_MENU && W.menu_from == MODE_BATTLE)) battle_status(bs, sizeof(bs));
    snprintf(buf, n,
             "mode=%s map=%d floor=%d x=%d y=%d tile=%d zone=%d lamps=%d won=%d gold=%lu lv=%d,%d,%d "
             "hp=%d,%d,%d mp=%d,%d,%d items=%d,%d,%d,%d battles=%lu steps=%lu danger=%d msg=%d menu=%s page=%d "
             "town=%d song=%s wipe=%.2f mp=%s p2=%d %s",
             MODES[W.mode % 7], W.map, W.floor, W.px, W.py, map_tile(W.map, W.px, W.py), zone_here(), W.lamps, W.won,
             (unsigned long)W.gold, W.hero[0].lv, W.hero[1].lv, W.hero[2].lv, W.hero[0].hp, W.hero[1].hp,
             W.hero[2].hp, W.hero[0].mp, W.hero[1].mp, W.hero[2].mp, W.items[0], W.items[1], W.items[2], W.items[3],
             (unsigned long)W.battles, (unsigned long)W.steps, W.danger, W.msg_n, MENUS[W.menu < 9 ? W.menu : 0],
             W.help_page, W.mode == MODE_TOWN ? W.town : -1, SONG_NAMES[W.song % SONG_COUNT], W.wipe, mp_state_name(),
             W.mp.peer_valid ? 1 : 0, bs);
}

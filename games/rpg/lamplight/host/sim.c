// Lamplight simulator: runs a scenario script against the game layer, writes frames as PNG and
// sound as WAV, and can play the whole game by itself (to check the balance).
//   lamp-sim [-s save.bin] [-o outdir] [-n] script.txt     (-n: start without a save)
// LP_STATUS_EVERY=S in the environment prints the status line every S simulated seconds.
// Script commands (one per line, # comments). Coordinates are logical pixels 0..154.
//   wait S                     run S seconds (60 Hz steps)
//   down X Y | move X Y | up   touch
//   tap X Y                    quick touch
//   hold X Y S                 finger down at X Y for S seconds
//   walk DIR S                 hold a finger toward up / down / left / right for S seconds
//   boot | boothold S | pwr | pwrhold
//   big N                      tap row N of a one-column menu (towns, settings, lists)
//   grid N                     tap cell N of a two-column menu (the PWR menu, spells, items)
//   cmd N                      tap battle command N (0 FIGHT 1 MAGIC 2 ITEM 3 GUARD 4 RUN 5 AUTO)
//   foe K [N] | hero H         tap foe K of N (in a row), or hero H's column, in battle
//   set FIELD V                gold level lamps map heal sound enc battle wipe god items auto
//   warp TX TY                 put the party on a tile of the map it is on
//   goto TX TY [S]             walk there (fighting on AUTO when attacked), at most S seconds
//   fight [S]                  let AUTO finish the battle in progress
//   autoplay S                 play the game by itself for at most S simulated seconds
//   mapcheck                   every map at every lamp stage, every dungeon floor: all reachable, no dead ends
//   monkey S [C]               random presses (stretches of up to C seconds, 40 by default) (power cuts and sleep too) in turn with the bot for S seconds,
//                              failing on anything stuck: a scene change that never ends, a party in a
//                              wall, nonsense HP, or the bot unable to get anything to happen for 4 minutes
//   reload                     power cycle: game_init again, from the save
//   seed N
//   snap LABEL                 keep this frame for the contact sheet
//   sheet FILE [COLS]          write the kept frames as one PNG and forget them
//   png FILE                   this frame alone, 3x
//   wav FILE S                 run S seconds, recording the music and effects to a WAV
//   status                     print the status line
//   waituntil FIELD OP V MAXS  run until the check holds (FAIL after MAXS seconds)
//   expect FIELD OP V          check a field (mode map floor x y tile zone lamps won gold lv hp0 hp1 hp2 mp0
//                              mp1 mp2 battles defeats msg menu page town song danger chooser result
//                              items0..3 steps); OP is one of < <= == != >= >; prints FAIL and counts failures
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "host.h"
#include "png.h"

#define HZ 60
static const char *s_outdir = "out";
static int s_fail;
static game_motion_t s_m = {.gx = 0, .gy = 0.5f, .gz = 0.87f, .valid = true};
bool game_goal(int *gx, int *gy);

/* ------------------------------------------------------------------ frames */

static uint8_t s_frame[LH][LW];

static void render(void)
{
    static uint8_t px[LWP * TILE];
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        memset(px, P_BG, sizeof(px));
        band_t B = {px, y0, y0 + TILE > LH ? LH : y0 + TILE};
        game_draw(&B);
        for (int y = B.y0; y < B.y1; y++) memcpy(s_frame[y], px + (y - y0) * LWP, LW);
    }
}

static void to_rgb(uint8_t *out, int stride, int ox, int oy, int scale)
{
    for (int y = 0; y < LH; y++)
        for (int x = 0; x < LW; x++) {
            uint16_t c = gfx_palette[s_frame[y][x]];
            int r = ((c >> 11) & 0x1F) * 255 / 31, g = ((c >> 5) & 0x3F) * 255 / 63, b = (c & 0x1F) * 255 / 31;
            int dx = x - LC, dy = y - LC;
            if (dx * dx + dy * dy > 77 * 77) r = g = b = 40;   /* outside the round screen */
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++) {
                    uint8_t *o = out + ((oy + y * scale + sy) * stride + ox + x * scale + sx) * 3;
                    o[0] = (uint8_t)r, o[1] = (uint8_t)g, o[2] = (uint8_t)b;
                }
        }
}

#define MAX_SNAPS 16
static uint8_t s_snaps[MAX_SNAPS][LH][LW];
static char s_labels[MAX_SNAPS][64];
static int s_nsnap;

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    const int S = 2, cw = LW * S + 8, ch = LH * S + 8;
    int rows = (s_nsnap + cols - 1) / cols, W2 = cols * cw, H2 = rows * ch;
    uint8_t *img = calloc((size_t)W2 * H2 * 3, 1);
    for (int i = 0; i < s_nsnap; i++) {
        memcpy(s_frame, s_snaps[i], sizeof(s_frame));
        to_rgb(img, W2, (i % cols) * cw + 4, (i / cols) * ch + 4, S);
    }
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", s_outdir, file);
    png_write(path, img, W2, H2);
    printf("sheet %s:", path);
    for (int i = 0; i < s_nsnap; i++) printf(" [%s]", s_labels[i]);
    printf("\n");
    free(img);
    s_nsnap = 0;
}

/* ------------------------------------------------------------------ sound: the same synthesiser as the board */

static music_t s_music;
static FILE *s_wav;
static uint32_t s_wav_n;

void sim_sfx(int s);
void sim_sfx(int s) { music_sfx(&s_music, s); }

static void wav_header(FILE *f, uint32_t n)
{
    uint32_t sr = 16000, br = sr * 2, sz = n * 2;
    fwrite("RIFF", 1, 4, f);
    uint32_t v = 36 + sz;
    fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    v = 16, fwrite(&v, 4, 1, f);
    uint16_t h = 1;
    fwrite(&h, 2, 1, f);   /* PCM */
    fwrite(&h, 2, 1, f);   /* mono */
    fwrite(&sr, 4, 1, f);
    fwrite(&br, 4, 1, f);
    h = 2, fwrite(&h, 2, 1, f);
    h = 16, fwrite(&h, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&sz, 4, 1, f);
}

/* ------------------------------------------------------------------ input */

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
}

static void (*s_watch)(void);   /* checked every tick while set (the stuck hunt) */
static double s_deadline;       /* ... and past this the test itself is looping: give up */

static void run(double secs, void (*each)(void))
{
    int n = (int)(secs * HZ + 0.5);
    for (int i = 0; i < n; i++) {
        if (each) each();
        if (s_watch) s_watch();
        if (s_watch && sim_t > s_deadline) {
            printf("[%7.2f] FAIL the test is going round in circles; giving up\nFAILED\n", sim_t);
            exit(1);
        }
        sim_t += 1.0 / HZ;
        game_tick((float)sim_t, 1.0f / HZ, &s_m);
        game_sound_t g;
        game_sound(&g);
        music_play(&s_music, g.paused ? SONG_NONE : g.song);
        if (s_wav) {
            static int32_t mix[16000 / HZ + 1];
            int k = 16000 / HZ + ((s_wav_n % 3) == 0 ? 1 : 0);   /* 266.67 samples a tick */
            memset(mix, 0, sizeof(mix));
            music_render(&s_music, mix, k);
            for (int j = 0; j < k; j++) {
                int32_t v = mix[j];
                int16_t o = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
                fwrite(&o, 2, 1, s_wav);
            }
            s_wav_n += (uint32_t)k;
        }
        static double every = -1, next;
        if (every < 0) every = getenv("LP_STATUS_EVERY") ? atof(getenv("LP_STATUS_EVERY")) : 0;
        if (every > 0 && sim_t >= next) {
            char st[600];
            game_status(st, sizeof(st));
            printf("[%7.2f] %s\n", sim_t, st);
            next = sim_t + every;
        }
    }
}

static void tap_at(float x, float y)
{
    touch(EV_TOUCH_DOWN, x, y);
    run(0.08, NULL);
    touch(EV_TOUCH_UP, x, y);
    run(0.05, NULL);
}

static float big_y(int r) { return BIG_Y0 + r * BIG_DY + BIG_BH / 2.0f; }
static float grid_x(int i) { return GRID_X0 + (i & 1) * (GRID_BW + 2) + GRID_BW / 2.0f; }
static float grid_y(int i) { return GRID_Y0 + (i / 2) * GRID_DY + GRID_BH / 2.0f; }

/* ------------------------------------------------------------------ walking by itself */

static int s_dist[64][64];

static int map_w(void) { return W.map ? DG_N : OW_W; }
static int map_h(void) { return W.map ? DG_N : OW_H; }

/* a tile the walker may cross: walkable, and not a doorway it doesn't mean to go through */
static bool passable(int x, int y, int gx, int gy)
{
    if (x == gx && y == gy) return true;
    int t = map_tile(W.map, x, y);
    if (!tile_walkable(t)) return false;
    if (t == T_TOWN || t == T_CAVE || t == T_PEAK || t == T_SPIRE || t == T_UP || t == T_DOWN) return false;
    return true;
}

static void dist_from(int gx, int gy)
{
    static int q[64 * 64];
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) s_dist[y][x] = 1 << 20;
    int h = 0, t = 0, w = map_w(), hh = map_h();
    s_dist[gy][gx] = 0;
    q[t++] = gy * 64 + gx;
    static const int DX[4] = {0, -1, 1, 0}, DY[4] = {1, 0, 0, -1};
    while (h < t) {
        int p = q[h++], x = p % 64, y = p / 64;
        if (!(x == gx && y == gy) && !passable(x, y, gx, gy)) continue;
        for (int k = 0; k < 4; k++) {
            int nx = x + DX[k], ny = y + DY[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= hh || s_dist[ny][nx] <= s_dist[y][x] + 1) continue;
            if (!passable(nx, ny, gx, gy) && !(nx == W.px && ny == W.py)) continue;
            s_dist[ny][nx] = s_dist[y][x] + 1;
            q[t++] = ny * 64 + nx;
        }
    }
}

/* the way to step toward (gx, gy): 0 down 1 left 2 right 3 up, or -1 */
static const int DX4[4] = {0, -1, 1, 0}, DY4[4] = {1, 0, 0, -1};   /* down, left, right, up */

static int step_toward(int gx, int gy)
{
    dist_from(gx, gy);
    int best = -1, bd = s_dist[W.py][W.px];
    for (int k = 0; k < 4; k++) {
        int nx = W.px + DX4[k], ny = W.py + DY4[k];
        if (nx < 0 || ny < 0 || nx >= map_w() || ny >= map_h()) continue;
        if (s_dist[ny][nx] < bd) bd = s_dist[ny][nx], best = k;
    }
    return best;
}

static void finger_dir(int d)
{
    static const float AX[4] = {0, -1, 1, 0}, AY[4] = {1, 0, 0, -1};
    if (d < 0) {
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        return;
    }
    touch(W.touch ? EV_TOUCH_MOVE : EV_TOUCH_DOWN, LC + AX[d] * 40, LC + AY[d] * 40);
}

/* ------------------------------------------------------------------ the autoplayer */

static int s_cool;            /* ticks before the next press */
static int s_town_step;       /* where it is in a town visit */
static int s_gx = -1, s_gy = -1, s_wander_t;
static int s_heal_step;
static const int REQ[4] = {6, 12, 17, 22};   /* levels to take on each guardian */
static uint8_t s_last_lamps;
static uint32_t s_last_battles;
static float s_last_progress;

static int next_lamp(void) { return W.lamps & 1 ? (W.lamps & 2 ? (W.lamps & 4 ? 3 : 2) : 1) : 0; }
static int avg_lv(void) { return (W.hero[0].lv + W.hero[1].lv + W.hero[2].lv) / 3; }

static float party_hp(void)
{
    float a = 0, b = 0;
    for (int h = 0; h < NHERO; h++) a += W.hero[h].hp, b += hero_max(h, ST_HP);
    return a / b;
}

static bool needs_rest(void)
{
    int dead = 0;
    for (int h = 0; h < NHERO; h++) dead += W.hero[h].hp <= 0;
    bool wren_dry = W.hero[HERO_WREN].mp < 6 || W.hero[HERO_WREN].hp <= 0;
    bool sable_dry = W.hero[HERO_SABLE].mp < hero_max(HERO_SABLE, ST_MP) / 5;
    return dead > 0 || party_hp() < 0.45f || (wren_dry && party_hp() < 0.75f) || (wren_dry && sable_dry);
}

/* the nearest town on this region's side of the walls, by walking */
static int nearest_town(void)
{
    int best = -1, bd = 1 << 20;
    for (int t = 0; t < NTOWN; t++) {
        dist_from(PLACES[t].x, PLACES[t].y);
        if (s_dist[W.py][W.px] < bd) bd = s_dist[W.py][W.px], best = t;
    }
    return best;
}

static bool town_wants_us(int t)
{
    if (t < 0) return false;
    int tier = TOWNS[t].tier;
    for (int h = 0; h < NHERO; h++)
        for (int s = 0; s < 2; s++) {
            int have = s ? W.hero[h].armor : W.hero[h].weapon;
            if (have < tier && W.gold >= EQUIP[h][s][tier].price + 20u) return true;
        }
    return false;
}

static void press_boot(void)
{
    game_post_simple(EV_BOOT_DOWN, 0, 0);
    game_post_simple(EV_BOOT_UP, 0, 0);
}

/* heal on the move: Wren's MEND (or a TONIC) through the PWR menu */
static bool field_heal(void)
{
    int low = -1;
    for (int h = 0; h < NHERO; h++)
        if (W.hero[h].hp > 0 && W.hero[h].hp < hero_max(h, ST_HP) * 6 / 10 && (low < 0 || W.hero[h].hp < W.hero[low].hp))
            low = h;
    int dead = -1;
    for (int h = 0; h < NHERO; h++)
        if (W.hero[h].hp <= 0) dead = h;
    bool mend = W.hero[HERO_WREN].hp > 0 && W.hero[HERO_WREN].mp >= 3 && hero_knows(HERO_WREN, SP_MEND);
    if (dead >= 0 && W.items[IT_FEATHER]) {
        game_post_simple(EV_PWR_TAP, 0, 0), run(0.25, NULL);
        tap_at(grid_x(2), grid_y(2)), run(0.05, NULL);
        tap_at(LC, big_y(IT_FEATHER)), run(0.05, NULL);
        tap_at(LC, big_y(dead)), run(0.05, NULL);
        game_post_simple(EV_PWR_TAP, 0, 0), run(0.1, NULL);
        return true;
    }
    if (low < 0) return false;
    game_post_simple(EV_PWR_TAP, 0, 0), run(0.25, NULL);
    if (mend) {
        tap_at(grid_x(3), grid_y(3)), run(0.05, NULL);
        tap_at(LC, big_y(0)), run(0.05, NULL);   /* MEND is first */
    } else if (W.items[IT_TONIC]) {
        tap_at(grid_x(2), grid_y(2)), run(0.05, NULL);
        tap_at(LC, big_y(IT_TONIC)), run(0.05, NULL);
    } else {
        game_post_simple(EV_PWR_TAP, 0, 0), run(0.1, NULL);
        return false;
    }
    tap_at(LC, big_y(low)), run(0.05, NULL);
    game_post_simple(EV_PWR_TAP, 0, 0), run(0.1, NULL);
    return true;
}

static void town_turn(void)
{
    int t = W.town, tier = TOWNS[t].tier;
    /* the visit's page and the town's must agree (random presses can move the town's); if not,
     * back to the top page and start the visit again */
    int expect = s_town_step >= 2 && s_town_step <= 5 ? TOWN_SHOP_GEAR : TOWN_MAIN;
    if (W.town_page != expect) {
        if (W.town_page == TOWN_SHOP_ITEMS) tap_at(LC, big_y(IT_COUNT));
        else if (W.town_page == TOWN_SHOP_GEAR) tap_at(LC, big_y(4));
        s_town_step = 0;
        return;
    }
    switch (s_town_step) {
    case 0:   /* the inn, if anyone is short of anything */
        s_town_step = 1;
        for (int h = 0; h < NHERO; h++)
            if (W.hero[h].hp < hero_max(h, ST_HP) || W.hero[h].mp < hero_max(h, ST_MP) || W.hero[h].poison) {
                if (W.gold >= TOWNS[t].inn) tap_at(LC, big_y(0));
                break;
            }
        return;
    case 1:
        tap_at(LC, big_y(1));   /* SHOP: gear, hero 0 */
        s_town_step = 2;
        return;
    case 2: case 3: case 4: {
        int h = s_town_step - 2;
        for (int k = 0; k < NHERO && W.shop_hero != h; k++) tap_at(LC, big_y(2));
        /* weapons first, Sable's staff and Bram's blade before armour */
        for (int s = 0; s < 2; s++) {
            int have = s ? W.hero[h].armor : W.hero[h].weapon;
            if (have < tier && W.gold >= EQUIP[h][s][tier].price) tap_at(LC, big_y(s));
        }
        s_town_step++;
        return;
    }
    case 5: {   /* items: tonics, a feather or two, dew later on */
        tap_at(LC, big_y(3));
        int want[IT_COUNT] = {8, W.lamps ? 3 : 0, W.lamps ? 2 : 1, 2};
        for (int pass = 0; pass < 20; pass++)
            for (int i = 0; i < IT_COUNT; i++)
                if (W.items[i] < want[i] && (int)W.gold >= ITEMS[i].price + (i == IT_TONIC ? 0 : 40)) tap_at(LC, big_y(i));
        tap_at(LC, big_y(IT_COUNT));   /* back to gear */
        tap_at(LC, big_y(4));          /* back to the town */
        s_town_step = 6;
        return;
    }
    default:
        tap_at(LC, big_y(3));   /* LEAVE */
        s_town_step = 0;
        return;
    }
}

static void autoplay_tick(void)
{
    if (W.wipe_dir) {   /* a scene change: let go, so the next scene doesn't start with a step */
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        return;
    }
    if (s_cool > 0) { s_cool--; return; }
    if (W.msg_n) {
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        press_boot();
        s_cool = 12;
        return;
    }
    switch (W.mode) {
    case MODE_TITLE: press_boot(); s_cool = 20; return;
    case MODE_MENU: game_post_simple(EV_PWR_TAP, 0, 0); s_cool = 10; return;
    case MODE_END: if (W.mode_t > 9) press_boot(); s_cool = 30; return;
    case MODE_BATTLE:
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        if (!W.autob) game_post_simple(EV_SET, SET_AUTO, 1);
        s_cool = 10;
        return;
    case MODE_TOWN:
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        town_turn();
        s_cool = 8;
        return;
    default: break;
    }
    if (W.mode != MODE_FIELD) return;
    /* heal up between fights (standing still) */
    if (W.mv >= 1 && s_heal_step <= 0 && field_heal()) { s_heal_step = 30; return; }
    if (s_heal_step > 0) s_heal_step--;
    int next = next_lamp(), gx = -1, gy = -1;
    if (W.won) { finger_dir(-1); return; }
    if (W.map > 0) {
        int d = W.map - 1;
        bool done = d < 3 ? (W.lamps >> d & 1) : W.won;
        bool weak = needs_rest() && !(W.hero[HERO_WREN].mp >= 3 && hero_knows(HERO_WREN, SP_MEND) && W.hero[HERO_WREN].hp > 0);
        bool green = avg_lv() < REQ[d] - 2 && dg_altar.x >= 0;   /* the guardian's floor, too weak for it yet */
        bool fresh = party_hp() > 0.7f && W.hero[HERO_SABLE].mp >= hero_max(HERO_SABLE, ST_MP) / 2 &&
                     W.hero[HERO_WREN].mp >= hero_max(HERO_WREN, ST_MP) / 2;
        if (dg_spring.x >= 0 && !done && d == next && !green && !fresh) {
            gx = dg_spring.x, gy = dg_spring.y;   /* top up at the spring before the keeper */
        } else if (done || weak || d != next) {
            gx = dg_up.x, gy = dg_up.y;
        } else {
            for (int c = 0; c < 2; c++)
                if (dg[dg_chest[c].y][dg_chest[c].x] == T_CHEST) { gx = dg_chest[c].x, gy = dg_chest[c].y; break; }
            if (gx < 0 && !green) game_goal(&gx, &gy);
            if (gx < 0) {   /* grind on this floor: wander */
                if (s_gx < 0 || (W.px == s_gx && W.py == s_gy) || --s_wander_t <= 0) {
                    for (int k = 0; k < 200; k++) {
                        int x = rand() % DG_N, y = rand() % DG_N;
                        if (map_tile(W.map, x, y) == T_FLOOR) { s_gx = x, s_gy = y; break; }
                    }
                    s_wander_t = 400;
                }
                gx = s_gx, gy = s_gy;
            }
        }
    } else {
        int t = nearest_town();
        if (needs_rest() || town_wants_us(t)) {
            if (needs_rest() && W.gold < TOWNS[t].inn) { /* broke: rest anyway is impossible; keep going */ }
            else gx = PLACES[t].x, gy = PLACES[t].y;
        }
        if (gx < 0 && avg_lv() < REQ[next] - 3) {   /* too green for the next dungeon: wander near its town */
            t = next < NTOWN ? next : NTOWN - 1;
            if (s_gx < 0 || (W.px == s_gx && W.py == s_gy) || --s_wander_t <= 0) {
                for (int k = 0; k < 400; k++) {
                    int x = PLACES[t].x + rand() % 17 - 8, y = PLACES[t].y + rand() % 17 - 8;
                    int tt = map_tile(0, x, y);
                    if (tile_walkable(tt) && tile_danger(tt) >= 4 && ow_region[y][x] == ow_region[PLACES[t].y][PLACES[t].x]) {
                        s_gx = x, s_gy = y;
                        break;
                    }
                }
                s_wander_t = 600;
            }
            gx = s_gx, gy = s_gy;
        }
        if (gx < 0) game_goal(&gx, &gy);
    }
    int d = gx >= 0 ? step_toward(gx, gy) : -1;
    if (gx == W.px && gy == W.py)   /* standing on the stairs we want: step off, to step back on */
        for (int k = 0; k < 4 && d < 0; k++)
            if (tile_walkable(map_tile(W.map, W.px + DX4[k], W.py + DY4[k]))) d = k;
    static int lgx = -9, lgy = -9, lmap = -1, lfl = -1;
    if (getenv("LP_BOT") && (gx != lgx || gy != lgy || W.map != lmap || W.floor != lfl)) {
        fprintf(stderr, "[%7.1f] bot: map %d floor %d at %d,%d -> %d,%d (dir %d) rest=%d lv=%d\n", sim_t, W.map, W.floor,
                W.px, W.py, gx, gy, d, needs_rest(), avg_lv());
        lgx = gx, lgy = gy, lmap = W.map, lfl = W.floor;
    }
    if (d < 0 && gx >= 0 && abs(gx - W.px) + abs(gy - W.py) == 1)   /* next to a chest or the altar: walk into it */
        d = gx > W.px ? DIR_RIGHT : gx < W.px ? DIR_LEFT : gy > W.py ? DIR_DOWN : DIR_UP;
    if (d < 0) s_gx = -1;
    finger_dir(d);
}

static void autoplay(double secs)
{
    double t0 = sim_t, report = sim_t;
    s_last_lamps = W.lamps, s_last_battles = W.battles, s_last_progress = (float)sim_t;
    sim_quiet = true;
    while (sim_t - t0 < secs && !(W.won && W.mode == MODE_TITLE)) {
        run(1.0 / HZ, autoplay_tick);
        if (W.won ? s_last_lamps != 0xFF : W.lamps != s_last_lamps) {
            sim_quiet = false;
            int m = (int)(W.play_s / 60);
            printf("[%7.0f] LAMP %s: lamps=%d lv=%d/%d/%d gold=%lu battles=%lu defeats=%d play=%d:%02d\n", sim_t,
                   W.won ? "KING" : "lit", W.lamps, W.hero[0].lv, W.hero[1].lv, W.hero[2].lv, (unsigned long)W.gold,
                   (unsigned long)W.battles, W.defeats, m / 60, m % 60);
            sim_quiet = true;
            s_last_lamps = W.won ? 0xFF : W.lamps;
        }
        if (sim_t - report > 300) {
            report = sim_t;
            sim_quiet = false;
            char st[600];
            game_status(st, sizeof(st));
            printf("[%7.0f] %s\n", sim_t, st);
            sim_quiet = true;
        }
    }
    sim_quiet = false;
    if (W.touch) touch(EV_TOUCH_UP, LC, LC);
    run(0.02, NULL);
}

/* ------------------------------------------------------------------ stuck hunting */

static int s_inv_n;   /* failures printed by the stuck hunt (the rest are only counted) */

static void inv_fail(const char *what)
{
    s_fail++;
    if (s_inv_n++ >= 25) return;
    char st[600];
    game_status(st, sizeof(st));
    printf("[%7.2f] FAIL %s | %s\n", sim_t, what, st);
}

static int place_at(int x, int y)
{
    for (int p = 0; p < PL_COUNT; p++)
        if (PLACES[p].x == x && PLACES[p].y == y) return p;
    return -1;
}

static const int8_t D4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

/* the Vale from (x0, y0) with these lamps lit: a town can be walked through (you leave it where you
 * went in), a dungeon's mouth only walked into (you come out on the tile below it) */
static int ow_reach(uint8_t lamps, int x0, int y0, uint8_t seen[OW_H][OW_W])
{
    static uint16_t q[OW_W * OW_H];
    uint8_t keep = W.lamps;
    W.lamps = lamps;
    memset(seen, 0, OW_H * OW_W);
    int h = 0, t = 0;
    seen[y0][x0] = 1, q[t++] = (uint16_t)(y0 * OW_W + x0);
    while (h < t) {
        int i = q[h++], x = i % OW_W, y = i / OW_W, p = place_at(x, y);
        if (p >= NTOWN) continue;
        for (int k = 0; k < 4; k++) {
            int nx = x + D4[k][0], ny = y + D4[k][1];
            if (nx < 0 || ny < 0 || nx >= OW_W || ny >= OW_H || seen[ny][nx]) continue;
            if (!tile_walkable(map_tile(0, nx, ny))) continue;
            seen[ny][nx] = 1, q[t++] = (uint16_t)(ny * OW_W + nx);
        }
    }
    W.lamps = keep;
    return t;
}

/* a dungeon floor from (x0, y0): the stairs are walked onto, never through (they take you away) */
static int dg_reach(int x0, int y0, uint8_t seen[DG_N][DG_N])
{
    static uint16_t q[DG_N * DG_N];
    memset(seen, 0, DG_N * DG_N);
    int h = 0, t = 0;
    seen[y0][x0] = 1, q[t++] = (uint16_t)(y0 * DG_N + x0);
    while (h < t) {
        int i = q[h++], x = i % DG_N, y = i / DG_N;
        if ((x != x0 || y != y0) && (dg[y][x] == T_UP || dg[y][x] == T_DOWN)) continue;
        for (int k = 0; k < 4; k++) {
            int nx = x + D4[k][0], ny = y + D4[k][1];
            if (nx < 0 || ny < 0 || nx >= DG_N || ny >= DG_N || seen[ny][nx]) continue;
            if (!tile_walkable(map_tile(1, nx, ny))) continue;
            seen[ny][nx] = 1, q[t++] = (uint16_t)(ny * DG_N + nx);
        }
    }
    return t;
}

/* can the party, having walked from the stairs, stand next to (x, y) and face it? */
static bool dg_touchable(int x, int y, uint8_t seen[DG_N][DG_N])
{
    for (int k = 0; k < 4; k++) {
        int nx = x + D4[k][0], ny = y + D4[k][1];
        if (nx < 0 || ny < 0 || nx >= DG_N || ny >= DG_N) continue;
        if (seen[ny][nx] && dg[ny][nx] != T_UP && dg[ny][nx] != T_DOWN) return true;
    }
    return false;
}

/* every map, every lamp stage, every dungeon floor: can each thing the story needs be reached, and
 * can the party always get back out? */
static void mapcheck(void)
{
    char t[160];
    int fails0 = s_fail;
    uint8_t keep_lamps = W.lamps, keep_won = W.won;
    uint16_t keep_chests[NDUNGEON];
    memcpy(keep_chests, W.chests, sizeof(keep_chests));

    /* the Vale: stage s has the first s lamps lit; the place p opens at stage OPEN[p] */
    static const uint8_t LAMPS[4] = {0, 1, 3, 7};
    static const uint8_t OPEN[PL_COUNT] = {0, 1, 2, 0, 1, 2, 3};   /* HEARTH BRINE EMBER MOSS TIDE CINDER SPIRE */
    static uint8_t seen[OW_H][OW_W];
    int hx = PLACES[PL_HEARTH].x, hy = PLACES[PL_HEARTH].y + 1;
    for (int s = 0; s < 4; s++) {
        int n = ow_reach(LAMPS[s], hx, hy, seen);
        int far = 0;
        for (int p = 0; p < PL_COUNT; p++) {
            int px = PLACES[p].x, py = PLACES[p].y;
            bool in = seen[py][px], door = py + 1 < OW_H && seen[py + 1][px];
            if (s >= OPEN[p] && !in) { snprintf(t, sizeof(t), "stage %d: %s can't be reached", s, PLACES[p].name); inv_fail(t); }
            if (s < OPEN[p] && in) { snprintf(t, sizeof(t), "stage %d: %s reached too early", s, PLACES[p].name); inv_fail(t); }
            /* you come out of a place (or wake at an inn) on the tile below it: it must lead home */
            if (in && !door) { snprintf(t, sizeof(t), "stage %d: below %s is cut off", s, PLACES[p].name); inv_fail(t); }
            if (in) far = s;
        }
        (void)far;
        printf("  vale stage %d (lamps %d): %d tiles reachable from Hearth\n", s, LAMPS[s], n);
    }
    /* the rest of the open ground that nobody can reach is only scenery, but say how much */
    int lost = 0;
    for (int y = 0; y < OW_H; y++)
        for (int x = 0; x < OW_W; x++) lost += !seen[y][x] && tile_walkable(map_tile(0, x, y));
    printf("  vale: %d open tiles out of reach (islands)\n", lost);

    /* the dungeons: each floor, with its chests shut and opened, its lamp cold and lit */
    static uint8_t a[DG_N][DG_N], b[DG_N][DG_N];
    for (int d = 0; d < NDUNGEON; d++)
        for (int f = 0; f < DUNGEON_FLOORS[d]; f++)
            for (int v = 0; v < 2; v++) {
                W.chests[d] = v ? 0xFFFF : 0;
                W.lamps = v ? 7 : 0, W.won = (uint8_t)v;
                dungeon_build(d, f);
                bool last = f == DUNGEON_FLOORS[d] - 1;
                pt_t sp[6] = {dg_up, dg_chest[0], dg_chest[1], last ? dg_altar : dg_down, dg_spring, {-1, -1}};
                int nsp = last ? 5 : 4;
                int f0 = s_fail;
                char where[48];
                snprintf(where, sizeof(where), "%s floor %d (%s)", PLACES[PL_MOSS + d].name, f + 1, v ? "done" : "new");
                for (int i = 0; i < nsp; i++) {
                    if (sp[i].x < 1 || sp[i].y < 1 || sp[i].x >= DG_N - 1 || sp[i].y >= DG_N - 1) {
                        snprintf(t, sizeof(t), "%s: thing %d at %d,%d is off the floor", where, i, sp[i].x, sp[i].y);
                        inv_fail(t);
                    }
                    for (int j = 0; j < i; j++)
                        if (sp[i].x == sp[j].x && sp[i].y == sp[j].y) {
                            snprintf(t, sizeof(t), "%s: things %d and %d share %d,%d", where, j, i, sp[i].x, sp[i].y);
                            inv_fail(t);
                        }
                }
                if (s_fail != f0) continue;
                int na = dg_reach(dg_up.x, dg_up.y, a);
                /* down the stairs (or on to the keeper), and every chest and the spring, from the way in */
                if (!last && !a[dg_down.y][dg_down.x]) { snprintf(t, sizeof(t), "%s: no way down", where); inv_fail(t); }
                if (last && !dg_touchable(dg_altar.x, dg_altar.y, a)) { snprintf(t, sizeof(t), "%s: the altar is walled in", where); inv_fail(t); }
                if (last && !dg_touchable(dg_spring.x, dg_spring.y, a)) { snprintf(t, sizeof(t), "%s: the spring is walled in", where); inv_fail(t); }
                for (int c = 0; c < 2; c++)
                    if (!dg_touchable(dg_chest[c].x, dg_chest[c].y, a)) { snprintf(t, sizeof(t), "%s: chest %d is walled in", where, c); inv_fail(t); }
                /* coming up from below: back to the way out */
                if (!last) {
                    dg_reach(dg_down.x, dg_down.y, b);
                    if (!b[dg_up.y][dg_up.x]) { snprintf(t, sizeof(t), "%s: no way up from the stairs down", where); inv_fail(t); }
                }
                /* the stairs must have somewhere to step off to */
                int off = 0;
                for (int k = 0; k < 4; k++) off += tile_walkable(dg[dg_up.y + D4[k][1]][dg_up.x + D4[k][0]]);
                if (!off) { snprintf(t, sizeof(t), "%s: nowhere to step off the stairs", where); inv_fail(t); }
                int floor_n = 0, cut = 0;
                for (int y = 0; y < DG_N; y++)
                    for (int x = 0; x < DG_N; x++)
                        if (tile_walkable(dg[y][x])) floor_n++, cut += !a[y][x];
                if (cut) { snprintf(t, sizeof(t), "%s: %d floor tiles cut off", where, cut); inv_fail(t); }
                if (!v) printf("  %-22s %3d tiles, %3d reachable\n", where, floor_n, na);
            }
    W.lamps = keep_lamps, W.won = keep_won;
    memcpy(W.chests, keep_chests, sizeof(keep_chests));
    if (W.map > 0) dungeon_build(W.map - 1, W.floor);
    printf("[%7.2f] mapcheck: %s\n", sim_t, s_fail == fails0 ? "every place reachable, no dead ends" : "PROBLEMS");
}

/* ---- the monkey: random presses, then the bot has to be able to carry on */

static double s_wipe_since = -1;

static void invariants(void)
{
    char t[96];
    if (W.wipe_dir && W.mode != MODE_DARK) {
        if (s_wipe_since < 0) s_wipe_since = sim_t;
        else if (sim_t - s_wipe_since > 3) { inv_fail("a scene change that never finishes"); s_wipe_since = sim_t; }
    } else {
        s_wipe_since = -1;
    }
    if (W.map > NDUNGEON || (W.map && W.floor >= DUNGEON_FLOORS[W.map - 1])) inv_fail("on no map at all");
    else if (!tile_walkable(map_tile(W.map, W.px, W.py))) inv_fail("standing inside a wall");
    for (int h = 0; h < NHERO; h++) {
        const hero_t *x = &W.hero[h];
        if (x->hp < 0 || x->hp > hero_max(h, ST_HP) || x->mp < 0 || x->mp > hero_max(h, ST_MP)) {
            snprintf(t, sizeof(t), "hero %d has %d/%d HP %d/%d MP", h, x->hp, hero_max(h, ST_HP), x->mp, hero_max(h, ST_MP));
            inv_fail(t);
        }
    }
    if (W.msg_n > MSG_MAX) inv_fail("too many messages");
    if (W.mode == MODE_MENU && (W.menu_from == MODE_MENU || W.menu_from == MODE_DARK)) inv_fail("a menu that returns to a menu");
    if (W.mode > MODE_END) inv_fail("no such mode");
}

static float rnd01(void) { return (float)rand() / (float)RAND_MAX; }

/* somewhere worth pressing: the buttons of whatever screen this might be, or anywhere at all */
static void monkey_point(float *x, float *y)
{
    int r = rand() % 6;
    if (r == 0) *x = LC, *y = big_y(rand() % 6);
    else if (r == 1) { int i = rand() % 8; *x = grid_x(i), *y = grid_y(i); }
    else if (r == 2) {
        int k = rand() % 6;
        *x = CMD_X0 + (k % 3) * (CMD_BW + 2) + CMD_BW / 2.0f, *y = CMD_Y0 + (k / 3) * CMD_DY + CMD_BH / 2.0f;
    } else if (r == 3) *x = LC + (rand() % 3 - 1) * 46, *y = FOE_Y;
    else if (r == 4) *x = (float)hero_col_x(rand() % 3), *y = STRIP_Y + 12;
    else *x = rnd01() * LW, *y = rnd01() * LH;
}

static void monkey_press(void)
{
    int r = rand() % 100;
    float x, y;
    if (W.mode == MODE_TITLE && r < 40) r = 60;   /* never NEW GAME: starting over is a choice, not a trap */
    if (r < 32) {
        monkey_point(&x, &y);
        tap_at(x, y);
    } else if (r < 50) {   /* walk (or run) a while */
        bool run_ = rand() % 3 == 0;
        if (run_) game_post_simple(EV_BOOT_DOWN, 0, 0);
        finger_dir(rand() % 4);
        run(0.1 + rnd01() * 2.5, NULL);
        finger_dir(-1);
        if (run_) game_post_simple(EV_BOOT_UP, 0, 0);
        run(0.02, NULL);
    } else if (r < 66) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        run(0.1, NULL);
        game_post_simple(EV_BOOT_UP, 0, 0);
        run(0.05, NULL);
    } else if (r < 71) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        run(0.7 + rnd01() * 1.5, NULL);
        game_post_simple(EV_BOOT_UP, 0, 0);
        run(0.02, NULL);
    } else if (r < 82) {
        game_post_simple(EV_PWR_TAP, 0, 0);
        run(0.05 + rnd01() * 0.4, NULL);
    } else if (r < 88) {   /* the screen off for a while, then woken any way at all */
        game_post_simple(EV_PWR_HOLD, 0, 0);
        run(0.05 + rnd01() * 4, NULL);
        if (W.mode != MODE_DARK) inv_fail("the screen came back on by itself");
        int w = rand() % 3;
        if (w == 0) { monkey_point(&x, &y); tap_at(x, y); }
        else if (w == 1) { game_post_simple(EV_BOOT_DOWN, 0, 0); run(0.1, NULL); game_post_simple(EV_BOOT_UP, 0, 0); }
        else game_post_simple(EV_PWR_TAP, 0, 0);
        run(0.05, NULL);
        if (W.mode != MODE_MENU || W.menu != MENU_MAIN) inv_fail("waking up pressed something as well");
    } else if (r < 91) {   /* the power goes: start again from the save */
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        game_init();
        run(0.05, NULL);
    } else {
        run(0.05 + rnd01() * 2.5, NULL);
    }
}

static uint32_t progress_sig(void)
{
    uint32_t s = W.steps * 2654435761u ^ W.battles * 40503u ^ (uint32_t)W.mode << 3 ^ (uint32_t)W.map << 7 ^
                 (uint32_t)W.floor << 11 ^ (uint32_t)W.lamps << 13 ^ (uint32_t)W.won << 17 ^ (uint32_t)W.msg_n << 19;
    for (int h = 0; h < NHERO; h++) s = s * 31 + (uint32_t)W.hero[h].hp;
    return s;
}

/* random presses and the bot in turn for SECS; whenever the bot has the controls it must get on */
static void monkey(double secs, double chaos_max)
{
    double t0 = sim_t, chaos = 0;
    int rounds = 0;
    s_watch = invariants;
    s_deadline = sim_t + secs + 900;
    s_inv_n = 0;
    while (sim_t - t0 < secs && !(W.won && W.mode == MODE_TITLE)) {
        double until = sim_t + 3 + rnd01() * chaos_max, c0 = sim_t;
        sim_quiet = true;
        while (sim_t < until) monkey_press();
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        if (W.boot) game_post_simple(EV_BOOT_UP, 0, 0);
        chaos += sim_t - c0;
        /* the bot takes over: something must keep happening */
        double b_until = sim_t + 30 + rnd01() * 200, last = sim_t;
        uint32_t sig = progress_sig();
        while (sim_t < b_until && !(W.won && W.mode == MODE_TITLE)) {
            run(1.0 / HZ, autoplay_tick);
            uint32_t s2 = progress_sig();
            if (s2 != sig) sig = s2, last = sim_t;
            else if (sim_t - last > 240) {
                sim_quiet = false;
                inv_fail("nothing has happened for 4 minutes with the bot playing");
                sim_quiet = true;
                last = sim_t;
            }
        }
        rounds++;
        sim_quiet = false;
    }
    sim_quiet = false;
    if (W.touch) touch(EV_TOUCH_UP, LC, LC);
    run(0.02, NULL);
    s_watch = NULL;
    printf("[%7.2f] monkey: %d rounds, %.0f s of random presses; lamps=%d won=%d lv=%d battles=%lu defeats=%d\n", sim_t,
           rounds, chaos, W.lamps, W.won, W.hero[0].lv, (unsigned long)W.battles, W.defeats);
}

/* ------------------------------------------------------------------ status */

static double field(const char *name, bool *ok)
{
    *ok = true;
    if (!strcmp(name, "mode")) return W.mode;
    if (!strcmp(name, "map")) return W.map;
    if (!strcmp(name, "floor")) return W.floor;
    if (!strcmp(name, "x")) return W.px;
    if (!strcmp(name, "y")) return W.py;
    if (!strcmp(name, "tile")) return map_tile(W.map, W.px, W.py);
    if (!strcmp(name, "zone")) return zone_here();
    if (!strcmp(name, "lamps")) return W.lamps;
    if (!strcmp(name, "won")) return W.won;
    if (!strcmp(name, "gold")) return W.gold;
    if (!strcmp(name, "lv")) return W.hero[0].lv;
    if (!strncmp(name, "hp", 2) && isdigit((unsigned char)name[2])) return W.hero[(name[2] - '0') % 3].hp;
    if (!strncmp(name, "mp", 2) && isdigit((unsigned char)name[2])) return W.hero[(name[2] - '0') % 3].mp;
    if (!strncmp(name, "items", 5) && isdigit((unsigned char)name[5])) return W.items[(name[5] - '0') % IT_COUNT];
    if (!strcmp(name, "battles")) return W.battles;
    if (!strcmp(name, "defeats")) return W.defeats;
    if (!strcmp(name, "msg")) return W.msg_n;
    if (!strcmp(name, "menu")) return W.menu;
    if (!strcmp(name, "page")) return W.help_page;
    if (!strcmp(name, "town")) return W.mode == MODE_TOWN ? W.town : -1;
    if (!strcmp(name, "song")) return W.song;
    if (!strcmp(name, "danger")) return W.danger;
    if (!strcmp(name, "steps")) return W.steps;
    if (!strcmp(name, "sound")) return W.sound;
    if (!strcmp(name, "chooser")) return battle_ready_hero();
    if (!strcmp(name, "result")) return W.mode == MODE_BATTLE ? (battle_busy() ? -1 : 0) : -2;
    if (!strcmp(name, "auto")) return W.autob;
    if (!strcmp(name, "springx")) return dg_spring.x;
    if (!strcmp(name, "springy")) return dg_spring.y;
    if (!strcmp(name, "altarx")) return dg_altar.x;
    if (!strcmp(name, "altary")) return dg_altar.y;
    if (!strcmp(name, "downx")) return dg_down.x;
    if (!strcmp(name, "downy")) return dg_down.y;
    if (!strcmp(name, "chestx")) return dg_chest[0].x;
    if (!strcmp(name, "chesty")) return dg_chest[0].y;
    if (!strcmp(name, "weapon0")) return W.hero[0].weapon;
    if (!strcmp(name, "defeats")) return W.defeats;
    if (!strcmp(name, "wipe")) return W.wipe;
    if (!strcmp(name, "mpstate")) return W.mp.state;
    if (!strcmp(name, "mplinked")) return W.mp.linked ? 1 : 0;
    if (!strcmp(name, "mpp2")) return W.mp.peer_valid ? 1 : 0;
    if (!strcmp(name, "mpassists")) return W.mp.assists_got;
    if (!strcmp(name, "mpgifts")) return W.mp.gifts_got;
    if (!strcmp(name, "mptx")) return sim_mp_tx_count();
    *ok = false;
    return 0;
}

static bool compare(double v, const char *op, double want)
{
    return !strcmp(op, "<") ? v < want : !strcmp(op, "<=") ? v <= want : !strcmp(op, "==") ? v == want :
           !strcmp(op, "!=") ? v != want : !strcmp(op, ">=") ? v >= want : v > want;
}

/* walk to a tile: the autoplayer's legs, fighting on AUTO */
static int s_goto_x, s_goto_y;
static void goto_tick(void)
{
    if (s_cool > 0) { s_cool--; return; }
    if (W.msg_n) { if (W.touch) touch(EV_TOUCH_UP, LC, LC); press_boot(); s_cool = 12; return; }
    if (W.mode == MODE_BATTLE) {
        if (W.touch) touch(EV_TOUCH_UP, LC, LC);
        if (!W.autob) game_post_simple(EV_SET, SET_AUTO, 1);
        s_cool = 10;
        return;
    }
    if (W.mode != MODE_FIELD || W.wipe_dir) return;
    /* steer from the tile we're stepping onto, so the next step is chosen before we arrive */
    finger_dir(W.px == s_goto_x && W.py == s_goto_y ? -1 : step_toward(s_goto_x, s_goto_y));
}

int main(int argc, char **argv)
{
    const char *script = NULL;
    bool fresh = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-s") && i + 1 < argc) sim_save_path = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) s_outdir = argv[++i];
        else if (!strcmp(argv[i], "-n")) fresh = true;
        else script = argv[i];
    }
    if (fresh) remove(sim_save_path);
    FILE *f = !script || !strcmp(script, "-") ? stdin : fopen(script, "r");
    if (!f) { perror(script); return 2; }
    music_init(&s_music, 16000);
    game_init();
    char line[256];
    int ln = 0;
    while (fgets(line, sizeof(line), f)) {
        ln++;
        char *c = strchr(line, '#');
        if (c) *c = 0;
        char cmd[32] = "", a[64] = "", b[64] = "", d[64] = "";
        int n = sscanf(line, "%31s %63s %63s %63s", cmd, a, b, d);
        if (n < 1) continue;
        if (!strcmp(cmd, "wait")) run(atof(a), NULL);
        else if (!strcmp(cmd, "down")) touch(EV_TOUCH_DOWN, (float)atof(a), (float)atof(b));
        else if (!strcmp(cmd, "move")) touch(EV_TOUCH_MOVE, (float)atof(a), (float)atof(b));
        else if (!strcmp(cmd, "up")) { touch(EV_TOUCH_UP, LC, LC); run(0.02, NULL); }
        else if (!strcmp(cmd, "tap")) tap_at((float)atof(a), (float)atof(b));
        else if (!strcmp(cmd, "hold")) {
            touch(EV_TOUCH_DOWN, (float)atof(a), (float)atof(b));
            run(atof(d), NULL);
            touch(EV_TOUCH_UP, (float)atof(a), (float)atof(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "walk")) {
            int dir = !strcmp(a, "down") ? 0 : !strcmp(a, "left") ? 1 : !strcmp(a, "right") ? 2 : 3;
            finger_dir(dir);
            run(atof(b), NULL);
            touch(EV_TOUCH_UP, LC, LC);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "big")) tap_at(LC, big_y(atoi(a)));
        else if (!strcmp(cmd, "grid")) tap_at(grid_x(atoi(a)), grid_y(atoi(a)));
        else if (!strcmp(cmd, "cmd")) {
            int k = atoi(a);
            tap_at(CMD_X0 + (k % 3) * (CMD_BW + 2) + CMD_BW / 2.0f, CMD_Y0 + (k / 3) * CMD_DY + CMD_BH / 2.0f);
        } else if (!strcmp(cmd, "foe")) {
            int k = atoi(a), nf = n >= 3 ? atoi(b) : 3;   /* foe K [N]: the K-th of N in a row */
            tap_at(LC + (k - (nf - 1) / 2.0f) * 46, FOE_Y);
        } else if (!strcmp(cmd, "hero")) tap_at(hero_col_x(atoi(a)), STRIP_Y + 12);
        else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            run(0.1, NULL);
            game_post_simple(EV_BOOT_UP, 0, 0);
            run(0.05, NULL);
        } else if (!strcmp(cmd, "boothold")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            run(atof(a), NULL);
            game_post_simple(EV_BOOT_UP, 0, 0);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            run(0.05, NULL);
        } else if (!strcmp(cmd, "pwrhold")) {
            game_post_simple(EV_PWR_HOLD, 0, 0);
            run(0.05, NULL);
        } else if (!strcmp(cmd, "set")) {
            int k = -1;
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, SET_NAMES[i])) k = i;
            if (k < 0) { printf("line %d: unknown field %s\n", ln, a); s_fail++; continue; }
            game_post_simple(EV_SET, k, atoi(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "warp")) {
            game_post_simple(EV_WARP, atoi(a), atoi(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "goto")) {
            /* goto X Y [S], or goto spring|altar|down|chest [S]: walk there (a landmark: until something
             * happens: a message, a scene change or a fight) */
            static const struct { const char *name; pt_t *p; } MARKS[] = {
                {"spring", &dg_spring}, {"altar", &dg_altar}, {"down", &dg_down}, {"chest", &dg_chest[0]}};
            int mark = -1;
            for (int i = 0; i < 4; i++)
                if (!strcmp(a, MARKS[i].name)) mark = i;
            double lim = mark >= 0 ? (n >= 3 ? atof(b) : 120) : (n >= 4 ? atof(d) : 120), t0 = sim_t;
            if (mark >= 0) s_goto_x = MARKS[mark].p->x, s_goto_y = MARKS[mark].p->y;
            else s_goto_x = atoi(a), s_goto_y = atoi(b);
            if (s_goto_x < 0 || s_goto_y < 0 || s_goto_x >= map_w() || s_goto_y >= map_h()) {
                printf("[%7.2f] FAIL line %d: nowhere to go (%s is %d,%d here)\n", sim_t, ln, a, s_goto_x, s_goto_y);
                s_fail++;
                continue;
            }
            while (sim_t - t0 < lim && !(W.mode == MODE_FIELD && W.px == s_goto_x && W.py == s_goto_y && W.mv >= 1)) {
                if (mark >= 0 && (W.msg_n || W.wipe_dir > 0 || W.mode != MODE_FIELD)) break;
                run(1.0 / HZ, goto_tick);
            }
            if (W.touch) touch(EV_TOUCH_UP, LC, LC);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "fight")) {
            double lim = n >= 2 ? atof(a) : 120, t0 = sim_t;
            while (sim_t - t0 < lim && (W.mode == MODE_BATTLE || W.msg_n || W.wipe_dir)) run(1.0 / HZ, goto_tick);
        } else if (!strcmp(cmd, "bench")) {
            /* bench E LV GEAR N [ITEMS]: N fights on AUTO against enemy E at level LV in gear tier GEAR,
             * each from the same field state, for tuning bosses */
            int e = 0, lv = 1, gear = 0, nf = 1, items = 3;
            sscanf(line, "%*s %d %d %d %d %d", &e, &lv, &gear, &nf, &items);
            if (e < 0 || e >= E_COUNT || nf < 1) { printf("line %d: bench E LV GEAR N [ITEMS]\n", ln); s_fail++; continue; }
            static world_t keep;
            game_post_simple(EV_SET, SET_LEVEL, lv);
            game_post_simple(EV_SET, SET_GEAR, gear);
            game_post_simple(EV_SET, SET_ITEMS, items);
            game_post_simple(EV_SET, SET_AUTO, 1);
            run(0.05, NULL);
            keep = W;
            if (getenv("LP_BENCH_STATS"))
                for (int h = 0; h < NHERO; h++)
                    printf("  %-5s lv %d: hp %d mp %d atk %d def %d mag %d spd %d\n", CLASSES[h].name, W.hero[h].lv,
                           hero_max(h, ST_HP), hero_max(h, ST_MP), hero_stat(h, ST_ATK), hero_stat(h, ST_DEF),
                           hero_stat(h, ST_MAG), hero_stat(h, ST_SPD));
            int wins = 0;
            double foe_left = 0;
            double tsum = 0, tmin = 1e9, tmax = 0, hpsum = 0;
            for (int k = 0; k < nf; k++) {
                W = keep;
                sim_seed(7000u + (uint32_t)k);
                uint32_t d0 = W.defeats;
                game_post_simple(EV_SET, SET_BATTLE, e);
                double t0 = sim_t;
                while (W.mode != MODE_BATTLE && sim_t - t0 < 5) run(1.0 / HZ, NULL);
                t0 = sim_t;
                float hp = 0;
                while (W.mode == MODE_BATTLE && !W.msg_n && sim_t - t0 < 900) {
                    run(1.0 / HZ, NULL);
                    if (W.mode == MODE_BATTLE && !W.msg_n) {
                        hp = 0;
                        for (int h = 0; h < NHERO; h++) hp += (float)W.hero[h].hp / (float)hero_max(h, ST_HP);
                    }
                }
                double dt = sim_t - t0;
                foe_left += battle_foe_hp_frac();
                for (double t1 = sim_t; (W.msg_n || W.wipe_dir || W.mode == MODE_BATTLE) && sim_t - t1 < 60;)
                    run(1.0 / HZ, goto_tick);
                bool won = W.defeats == d0 && dt < 900;
                wins += won, tsum += dt, tmin = dt < tmin ? dt : tmin, tmax = dt > tmax ? dt : tmax;
                if (won) hpsum += hp / NHERO;
            }
            W = keep;
            printf("bench %-11s lv %2d gear %d: won %2d/%d, %3.0f s (%.0f-%.0f), %2.0f%% hp left when won, foe %2.0f%% left\n",
                   ENEMIES[e].name, lv, gear, wins, nf, tsum / nf, tmin, tmax, wins ? 100 * hpsum / wins : 0,
                   100 * foe_left / nf);
        } else if (!strcmp(cmd, "autoplay")) {
            autoplay(atof(a));
        } else if (!strcmp(cmd, "mapcheck")) {
            mapcheck();
        } else if (!strcmp(cmd, "monkey")) {
            monkey(atof(a), n >= 3 ? atof(b) : 40);
        } else if (!strcmp(cmd, "reload")) {
            sim_mp_reset();
            game_init();
        } else if (!strcmp(cmd, "mp")) {
            static uint8_t s_p2_seq = 1, s_p2_ev = 1;
            if (!strcmp(a, "link")) {
                sim_mp_link(true, n >= 3 ? atoi(b) : -52);
                run(0.08, NULL);
            } else if (!strcmp(a, "drop")) {
                sim_mp_link(false, 0);
                run(0.08, NULL);
            } else if (!strcmp(a, "peer") || !strcmp(a, "peerfight")) {
                /* mp peer MAP FLOOR X Y  |  mp peerfight FOE [BOSS] */
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
                p[1] = s_p2_seq++;
                if (!strcmp(a, "peer")) {
                    int m = atoi(b), fl = atoi(d), x = W.px + 2, y = W.py;
                    char e[32] = "", g[32] = "";
                    sscanf(line, "%*s %*s %*s %*s %31s %31s", e, g);
                    if (e[0]) x = atoi(e);
                    if (g[0]) y = atoi(g);
                    p[2] = (uint8_t)m; p[3] = (uint8_t)fl;
                    p[4] = p[6] = (uint8_t)x; p[5] = p[7] = (uint8_t)y;
                    p[8] = 255;
                    p[9] = DIR_DOWN;
                    p[10] = 6; p[11] = 1; p[12] = 90;
                    p[13] = p[14] = p[15] = 255;
                } else {
                    int foe = atoi(b), boss = n >= 4 ? atoi(d) : 0;
                    p[2] = W.map; p[3] = W.floor;
                    p[4] = p[6] = (uint8_t)(W.px + 1); p[5] = p[7] = (uint8_t)W.py;
                    p[8] = 255;
                    p[9] = (uint8_t)(DIR_DOWN | (1u << 3) | (boss ? (1u << 5) : 0));
                    p[10] = 8; p[11] = 1; p[12] = 80;
                    p[13] = (uint8_t)foe; p[14] = 255; p[15] = 255;
                }
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else if (!strcmp(a, "strike")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_STRIKE;
                p[3] = (uint8_t)(n >= 3 ? atoi(b) : EL_FIRE);
                int16_t dmg = (int16_t)(n >= 4 ? atoi(d) : 25);
                p[4] = (uint16_t)dmg & 0xFF; p[5] = (uint16_t)dmg >> 8;
                p[6] = HERO_SABLE; p[7] = 0;
                p[8] = 0;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else if (!strcmp(a, "heal")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_HEAL;
                int16_t amt = (int16_t)(n >= 3 ? atoi(b) : 30);
                p[4] = (uint16_t)amt & 0xFF; p[5] = (uint16_t)amt >> 8;
                p[6] = HERO_WREN; p[7] = 0;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else if (!strcmp(a, "tonic")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_TONIC;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else if (!strcmp(a, "wave")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_WAVE;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else if (!strcmp(a, "lamp")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_LAMP;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.08, NULL);
            } else {
                printf("line %d: unknown mp cmd %s\n", ln, a);
                s_fail++;
            }
        } else if (!strcmp(cmd, "seed")) {
            sim_seed((uint32_t)strtoul(a, NULL, 0));
            srand((unsigned)strtoul(a, NULL, 0));
        } else if (!strcmp(cmd, "snap")) {
            render();
            if (s_nsnap < MAX_SNAPS) {
                memcpy(s_snaps[s_nsnap], s_frame, sizeof(s_frame));
                snprintf(s_labels[s_nsnap], sizeof(s_labels[0]), "%s", a);
                s_nsnap++;
            }
        } else if (!strcmp(cmd, "sheet")) {
            write_sheet(a, n >= 3 ? atoi(b) : 4);
        } else if (!strcmp(cmd, "png")) {
            render();
            static uint8_t img[LH * 3 * LW * 3 * 3];
            to_rgb(img, LW * 3, 0, 0, 3);
            char path[300];
            snprintf(path, sizeof(path), "%s/%s", s_outdir, a);
            png_write(path, img, LW * 3, LH * 3);
        } else if (!strcmp(cmd, "wav")) {
            char path[300];
            snprintf(path, sizeof(path), "%s/%s", s_outdir, a);
            s_wav = fopen(path, "wb");
            if (!s_wav) { perror(path); s_fail++; continue; }
            wav_header(s_wav, 0);
            s_wav_n = 0;
            run(atof(b), NULL);
            fseek(s_wav, 0, SEEK_SET);
            wav_header(s_wav, s_wav_n);
            fclose(s_wav);
            s_wav = NULL;
            printf("[%7.2f] wav %s: %.1f s\n", sim_t, path, s_wav_n / 16000.0);
        } else if (!strcmp(cmd, "status")) {
            char s[600];
            game_status(s, sizeof(s));
            printf("[%7.2f] %s\n", sim_t, s);
        } else if (!strcmp(cmd, "waituntil")) {
            char e[32] = "";
            sscanf(line, "%*s %*s %*s %*s %31s", e);
            bool ok;
            double want = atof(d), t0 = sim_t;
            while (!compare(field(a, &ok), b, want) && ok && sim_t - t0 < atof(e)) run(1.0 / HZ, NULL);
            if (!ok || !compare(field(a, &ok), b, want)) {
                printf("[%7.2f] FAIL line %d: %s never %s %g in %s s\n", sim_t, ln, a, b, want, e);
                s_fail++;
            }
        } else if (!strcmp(cmd, "expect")) {
            bool ok;
            double v = field(a, &ok), want = atof(d);
            if (!ok) { printf("line %d: unknown field %s\n", ln, a); s_fail++; continue; }
            if (!compare(v, b, want)) {
                printf("[%7.2f] FAIL line %d: %s = %g, expected %s %g\n", sim_t, ln, a, v, b, want);
                s_fail++;
            }
        } else {
            printf("line %d: unknown command %s\n", ln, cmd);
            s_fail++;
        }
    }
    printf("%s: %d failures\n", s_fail ? "FAILED" : "PASSED", s_fail);
    return s_fail ? 1 : 0;
}

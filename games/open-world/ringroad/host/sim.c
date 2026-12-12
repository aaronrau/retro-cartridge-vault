// Ring Road simulator: runs a scenario script against the game layer and writes frames as PNG.
//   rr-sim [-s save.bin] [-o outdir] [-n] script.txt     (-n: start without a save)
// RR_STATUS_EVERY=S in the environment prints the status line every S simulated seconds.
// Script commands (one per line, # comments). Coordinates are logical pixels 0..154.
//   wait S                     run S seconds (60 Hz steps)
//   down X Y | move X Y | up   touch
//   tap X Y                    quick touch
//   hold X Y S                 finger down at X Y for S seconds
//   drive DEG S [MAG]          finger toward DEG (0 = right, 90 = down) for S seconds; MAG 0..1
//   auto S                     autopilot for S seconds: drive along the roads to the job target
//   autojob S                  play the current job until it ends (at most S seconds): also takes cars,
//                              rams targets and stops at goals
//   boot | boothold S | pwr | pwrhold
//   tilt GX GY                 gravity in screen axes (z follows)
//   wheel DEG [S]              turn the board (held up) like a steering wheel to DEG, + = left, over S s
//   gyroflip                   the simulated gyro reads the other way round (the game should notice)
//   set FIELD V                cash mult heat job steer sound car wipe god
//   warp TX TY                 put the player on a tile
//   warpto KIND [N]            onto the pad of a place: garage bank precinct clinic paint beacon
//   reload                     power cycle: game_init again, from the save
//   seed N
//   mark                       remember the heading: the field "turned" is degrees since (+ = clockwise)
//   snap LABEL                 keep this frame for the contact sheet
//   sheet FILE [COLS]          write the kept frames as one PNG and forget them
//   png FILE                   this frame alone, 3x
//   status                     print the status line
//   waituntil FIELD OP V MAXS  run until the check holds (FAIL after MAXS seconds)
//   expect FIELD OP V          check a status field (mode cash mult heat seen job stage incar spd cops cars peds
//                              jobs x y tx ty tile ang menu page steer sound wheel rescues); OP is one of
//                              < <= == != >= >; prints FAIL and counts failures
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
static float s_gyro_sign = 1;   /* -1: a gyro that reads the other way round */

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

/* ------------------------------------------------------------------ input */

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
}

static void run(double secs, void (*each)(void))
{
    int n = (int)(secs * HZ + 0.5);
    for (int i = 0; i < n; i++) {
        if (each) each();
        sim_t += 1.0 / HZ;
        game_tick((float)sim_t, 1.0f / HZ, &s_m);
        static double every = -1, next;
        if (every < 0) every = getenv("RR_STATUS_EVERY") ? atof(getenv("RR_STATUS_EVERY")) : 0;
        if (every > 0 && sim_t >= next) {   /* debugging: a status line every so often */
            char st[400];
            game_status(st, sizeof(st));
            printf("[%7.2f] %s\n", sim_t, st);
            next = sim_t + every;
        }
    }
}

/* the autopilot: drive along the roads toward whatever the yellow pointer points at */
static uint8_t s_dist[MAP_N * MAP_N];
static int s_dist_tx = -1, s_dist_ty = -1;

static void auto_field(int gx, int gy)
{
    if (gx == s_dist_tx && gy == s_dist_ty) return;
    s_dist_tx = gx, s_dist_ty = gy;
    static uint16_t q[MAP_N * MAP_N];
    memset(s_dist, 255, sizeof(s_dist));
    int head = 0, tail = 0;
    if (!city_drivable(gx, gy)) return;
    s_dist[gy * MAP_N + gx] = 0;
    q[tail++] = (uint16_t)(gy * MAP_N + gx);
    while (head < tail) {
        int p = q[head++], x = p % MAP_N, y = p / MAP_N;
        for (int k = 0; k < 4; k++) {
            int nx = x + DIR_DX[k], ny = y + DIR_DY[k];
            if ((unsigned)nx >= MAP_N || (unsigned)ny >= MAP_N || s_dist[ny * MAP_N + nx] != 255) continue;
            int t = city_tile(nx, ny);
            if (!city_is_road(t) && t != T_WALK && t != T_PAD) continue;
            s_dist[ny * MAP_N + nx] = (uint8_t)(s_dist[p] < 253 ? s_dist[p] + 1 : 254);
            q[tail++] = (uint16_t)(ny * MAP_N + nx);
        }
    }
}

static float s_stuck, s_unstick;
static float s_mark;   /* the heading when the script last said "mark" */
static int s_boot_ticks;   /* BOOT is held down for this many more ticks */
static int s_boot_cool;    /* ticks before the next press: let the last one land first */
static bool s_smart;       /* autojob: also take cars, ram targets and stop at goals */

static void press_boot(void)
{
    if (s_boot_ticks || s_boot_cool) return;
    game_post_simple(EV_BOOT_DOWN, 0, 0);
    s_boot_ticks = 4;
    s_boot_cool = 30;
}

static void finger(float ang, float mag)
{
    float r = mag <= 0 ? 0 : 9 + mag * 42;
    touch(W.touch ? EV_TOUCH_MOVE : EV_TOUCH_DOWN, LC + cosf(ang) * r, LC + sinf(ang) * r);
}

/* the nearest car the player could take, or -1 */
static int nearest_car(float px, float py, float within)
{
    int best = -1;
    float bd = within * within;
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (!c->used || c->hp <= 0 || c->fire > 0 || c->role == R_WRECK || c->role == R_POLICE) continue;
        float d = dist2(c->x, c->y, px, py);
        if (d < bd) bd = d, best = i;
    }
    return best;
}

static void autopilot(void)
{
    float gx, gy;
    if (s_boot_ticks && --s_boot_ticks == 0) game_post_simple(EV_BOOT_UP, 0, 0);
    if (s_boot_cool) s_boot_cool--;
    if (s_unstick > 0) {   /* backing out of a crash: finger behind the car */
        s_unstick -= 1.0f / HZ;
        finger(W.in_car ? W.cars[W.car].a + PI_F + 0.4f : W.pa + PI_F, 0.8f);
        return;
    }
    if (W.in_car && car_speed(&W.cars[W.car]) < 5) {
        s_stuck += 1.0f / HZ;
        if (s_stuck > 1.0f) { s_stuck = 0; s_unstick = 0.9f; }
    } else {
        s_stuck = 0;
    }
    float px = player_x(), py = player_y();
    float v = W.in_car ? car_speed(&W.cars[W.car]) : 0;
    const job_t *J = &W.job;
    if (s_smart) {
        /* boost: ram the named car to stop it, hop out, take it */
        if (J->type == J_BOOST && J->car >= 0 && W.cars[J->car].used && !(W.in_car && W.car == J->car)) {
            const car_t *t = &W.cars[J->car];
            float d = sqrtf(dist2(px, py, t->x, t->y)), ang = atan2f(t->y - py, t->x - px);
            if (!W.in_car && d < 60) {   /* close: walk up and take it (far: get any car first, below) */
                float reach = MODELS[t->model].len * 0.5f + 10;
                if (d < reach) press_boot();
                finger(ang, d < reach ? 0 : 1);
                return;
            }
            if (W.in_car && d < 70) {
                if (car_speed(t) < 8 && d < 40) {
                    if (v < 28) press_boot();
                    finger(0, 0);
                } else {   /* a nudge, not a ram: close in at about its speed plus a little */
                    finger(ang, v > car_speed(t) + 30 ? 0 : v > car_speed(t) + 15 ? 0.45f : 1);
                }
                return;
            }
        }
        /* takedown: ram it */
        if (J->type == J_TAKEDOWN && J->car >= 0 && W.in_car && W.cars[J->car].used) {
            const car_t *t = &W.cars[J->car];
            if (dist2(px, py, t->x, t->y) < 80 * 80) {
                finger(atan2f(t->y - py, t->x - px), 1);
                return;
            }
        }
        /* a job that needs wheels, on foot: take the nearest car */
        if (!W.in_car && J->type) {
            int c = nearest_car(px, py, 400);
            if (c >= 0) {
                const car_t *t = &W.cars[c];
                float d = sqrtf(dist2(px, py, t->x, t->y)), reach = MODELS[t->model].len * 0.5f + 12;
                if (d < reach) press_boot();
                finger(atan2f(t->y - py, t->x - px), d < reach ? 0 : 1);
                return;
            }
        }
    }
    if (!game_target(&gx, &gy)) {
        touch(EV_TOUCH_UP, LC, LC);
        return;
    }
    float dg = sqrtf(dist2(px, py, gx, gy));
    /* goals you have to stop at: brake on the last stretch */
    if (s_smart && W.in_car && dg < 34 && J->type != J_RACE && J->type != J_TAKEDOWN && v > 22) {
        finger(0, 0);
        return;
    }
    auto_field((int)gx >> TSH, (int)gy >> TSH);
    int tx = (int)px >> TSH, ty = (int)py >> TSH;
    /* walk the field two steps ahead */
    int x = tx, y = ty;
    for (int s = 0; s < 2; s++) {
        int best = s_dist[y * MAP_N + x], bx = x, by = y;
        for (int k = 0; k < 4; k++) {
            int nx = x + DIR_DX[k], ny = y + DIR_DY[k];
            if ((unsigned)nx >= MAP_N || (unsigned)ny >= MAP_N) continue;
            if (s_dist[ny * MAP_N + nx] < best) { best = s_dist[ny * MAP_N + nx]; bx = nx; by = ny; }
        }
        x = bx, y = by;
    }
    float ax = x * TS + 8, ay = y * TS + 8;
    if (s_dist[ty * MAP_N + tx] == 255) {   /* off the roads (a park, a lot): to the nearest road first */
        int bd = 1 << 30;
        for (int r = 1; r < 12 && bd == 1 << 30; r++)
            for (int yy = ty - r; yy <= ty + r; yy++)
                for (int xx = tx - r; xx <= tx + r; xx++) {
                    if ((unsigned)xx >= MAP_N || (unsigned)yy >= MAP_N || s_dist[yy * MAP_N + xx] == 255) continue;
                    int d2 = (xx - tx) * (xx - tx) + (yy - ty) * (yy - ty);
                    if (d2 < bd) bd = d2, ax = xx * TS + 8, ay = yy * TS + 8;
                }
    }
    if (dg < 40) ax = gx, ay = gy;
    float ang = atan2f(ay - py, ax - px), mag = 0.75f;
    if (W.in_car) {
        float err = fabsf(angdiff(ang, W.cars[W.car].a));
        if (err > 0.5f && v > 60) mag = 0.0f;   /* brake for corners: a finger in the middle */
        if (s_smart && dg < 40 && J->type != J_RACE && J->type != J_TAKEDOWN) mag = 0.4f;
    }
    finger(ang, mag);
}

static float s_drive_ang, s_drive_mag;
static void drive_each(void)
{
    float r = 9 + s_drive_mag * 42;
    touch(W.touch ? EV_TOUCH_MOVE : EV_TOUCH_DOWN, LC + cosf(s_drive_ang) * r, LC + sinf(s_drive_ang) * r);
}

/* ------------------------------------------------------------------ status */

static double field(const char *name, bool *ok)
{
    *ok = true;
    if (!strcmp(name, "mode")) return W.mode;
    if (!strcmp(name, "cash")) return W.cash;
    if (!strcmp(name, "mult")) return W.mult;
    if (!strcmp(name, "heat")) return W.heat;
    if (!strcmp(name, "seen")) return W.seen;
    if (!strcmp(name, "job")) return W.job.type;
    if (!strcmp(name, "stage")) return W.job.stage;
    if (!strcmp(name, "incar")) return W.in_car;
    if (!strcmp(name, "spd")) return W.in_car ? car_speed(&W.cars[W.car]) : W.pspeed;
    if (!strcmp(name, "jobs")) return W.jobs_done;
    if (!strcmp(name, "x")) return player_x();
    if (!strcmp(name, "y")) return player_y();
    if (!strcmp(name, "menu")) return W.menu;
    if (!strcmp(name, "page")) return W.help_page;
    if (!strcmp(name, "steer")) return W.steer_mode;
    if (!strcmp(name, "sound")) return W.sound;
    if (!strcmp(name, "wheel")) return W.wheel * 57.2958f;
    if (!strcmp(name, "rescues")) return W.rescues;
    if (!strcmp(name, "blocked")) return W.t - W.blocked_t;   /* seconds since the car last touched something */
    if (!strcmp(name, "thr")) return W.in_car ? W.cars[W.car].thr : 0;
    if (!strcmp(name, "turned")) return angdiff(W.in_car ? W.cars[W.car].a : W.pa, s_mark) * 57.2958f;
    if (!strcmp(name, "ang")) return (W.in_car ? W.cars[W.car].a : W.pa) * 57.2958f;   /* heading, deg: 0 east, 90 south */
    if (!strcmp(name, "tile")) return city_tile((int)player_x() >> TSH, (int)player_y() >> TSH);
    if (!strcmp(name, "tx")) return (int)player_x() >> TSH;
    if (!strcmp(name, "ty")) return (int)player_y() >> TSH;
    int cops = 0, cars = 0, peds = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        if (!W.cars[i].used) continue;
        cars++;
        cops += W.cars[i].role == R_POLICE;
    }
    for (int i = 0; i < MAX_PEDS; i++) peds += W.peds[i].used;
    if (!strcmp(name, "cops")) return cops;
    if (!strcmp(name, "cars")) return cars;
    if (!strcmp(name, "peds")) return peds;
    if (!strcmp(name, "mpstate")) return W.mp.state;
    if (!strcmp(name, "mplinked")) return W.mp.linked ? 1 : 0;
    if (!strcmp(name, "mpmode")) return W.mp.mode;
    if (!strcmp(name, "mpphase")) return W.mp.phase;
    if (!strcmp(name, "mpwins")) return W.mp.my_wins;
    if (!strcmp(name, "mpp2wins")) return W.mp.peer_wins;
    if (!strcmp(name, "mpcp")) return W.mp.my_cp;
    if (!strcmp(name, "mpp2cp")) return W.mp.peer_cp;
    if (!strcmp(name, "mpcrown")) return W.mp.crown_holder;
    if (!strcmp(name, "mpp2")) return W.mp.peer_valid ? 1 : 0;
    if (!strcmp(name, "mptx")) return sim_mp_tx_count();
    *ok = false;
    return 0;
}

static bool compare(double v, const char *op, double want)
{
    return !strcmp(op, "<") ? v < want : !strcmp(op, "<=") ? v <= want : !strcmp(op, "==") ? v == want :
           !strcmp(op, "!=") ? v != want : !strcmp(op, ">=") ? v >= want : v > want;
}

static const char *const SET_NAMES[SET_COUNT_] = {"cash", "mult", "heat", "job", "steer", "sound", "car", "wipe", "god"};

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
        else if (!strcmp(cmd, "up")) touch(EV_TOUCH_UP, LC, LC);
        else if (!strcmp(cmd, "tap")) {
            touch(EV_TOUCH_DOWN, (float)atof(a), (float)atof(b));
            run(0.08, NULL);
            touch(EV_TOUCH_UP, (float)atof(a), (float)atof(b));
            run(0.05, NULL);
        } else if (!strcmp(cmd, "hold")) {
            touch(EV_TOUCH_DOWN, (float)atof(a), (float)atof(b));
            run(atof(d), NULL);
            touch(EV_TOUCH_UP, (float)atof(a), (float)atof(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "drive")) {
            s_drive_ang = (float)atof(a) * PI_F / 180;
            s_drive_mag = n >= 4 ? (float)atof(d) : 1.0f;
            run(atof(b), drive_each);
            touch(EV_TOUCH_UP, LC, LC);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "auto")) {
            run(atof(a), autopilot);
            touch(EV_TOUCH_UP, LC, LC);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "autojob")) {   /* play the current job until it ends, at most S seconds */
            s_smart = true;
            int jobs = W.jobs_done;
            for (double t = 0; t < atof(a) && W.job.type; t += 1.0 / HZ) run(1.0 / HZ, autopilot);
            s_smart = false;
            if (s_boot_ticks) s_boot_ticks = 0, game_post_simple(EV_BOOT_UP, 0, 0);
            touch(EV_TOUCH_UP, LC, LC);
            run(0.02, NULL);
            printf("[%7.2f] autojob: %s\n", sim_t, W.jobs_done > jobs ? "done" : W.job.type ? "still going" : "failed");
        } else if (!strcmp(cmd, "boot")) {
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
        } else if (!strcmp(cmd, "tilt")) {
            s_m.gx = (float)atof(a), s_m.gy = (float)atof(b);
            s_m.gz = sqrtf(fmaxf(0, 1 - s_m.gx * s_m.gx - s_m.gy * s_m.gy));
        } else if (!strcmp(cmd, "wheel")) {   /* wheel DEG S: turn the upright board to DEG (left +) over S s */
            float to = (float)atof(a) * PI_F / 180, secs = n >= 3 ? (float)atof(b) : 0.2f;
            float up = sqrtf(s_m.gx * s_m.gx + s_m.gy * s_m.gy), from = atan2f(-s_m.gx, s_m.gy);
            if (up < 0.3f) up = 0.5f;
            int k = (int)(secs * HZ + 0.5f);
            if (k < 1) k = 1;
            for (int i = 1; i <= k; i++) {
                float w = from + angdiff(to, from) * i / k;
                s_m.wz = s_gyro_sign * angdiff(to, from) / (k / (float)HZ);
                s_m.gx = -sinf(w) * up, s_m.gy = cosf(w) * up;
                run(1.0 / HZ, NULL);
            }
            s_m.wz = 0;
        } else if (!strcmp(cmd, "set")) {
            int k = -1;
            for (int i = 0; i < SET_COUNT_; i++) if (!strcmp(a, SET_NAMES[i])) k = i;
            if (k < 0) { printf("line %d: unknown field %s\n", ln, a); s_fail++; continue; }
            game_post_simple(EV_SET, k, atoi(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "warp")) {
            game_post_simple(EV_WARP, atoi(a), atoi(b));
            run(0.02, NULL);
        } else if (!strcmp(cmd, "warpto")) {   /* warpto garage|bank|precinct|clinic|paint|beacon [N]: onto its pad */
            static const char *const K[] = {"garage", "bank", "precinct", "clinic", "paint", "beacon"};
            static const int KIND[] = {PL_GARAGE, PL_BANK, PL_PRECINCT, PL_CLINIC, PL_PAINT, PL_BEACON};
            int pl = -1;
            for (int i = 0; i < 6; i++) if (!strcmp(a, K[i])) pl = city_place_of(KIND[i], n >= 3 ? atoi(b) : 0);
            if (pl < 0) { printf("line %d: no place %s\n", ln, a); s_fail++; continue; }
            game_post_simple(EV_WARP, city_place[pl].tx, city_place[pl].ty);
            run(0.02, NULL);
        } else if (!strcmp(cmd, "reload")) {   /* power cycle: the game starts again from its save */
            sim_mp_reset();
            game_init();
        } else if (!strcmp(cmd, "mp")) {
            /* Scripted virtual BLE peer actions for testing multiplayer */
            static uint8_t s_p2_seq = 1, s_p2_ev = 1;
            if (!strcmp(a, "link")) {
                sim_mp_link(true, n >= 3 ? atoi(b) : -54);
                run(0.05, NULL);
            } else if (!strcmp(a, "drop")) {
                sim_mp_link(false, 0);
                run(0.05, NULL);
            } else if (!strcmp(a, "peer") || !strcmp(a, "peerrel")) {
                float px = (float)atof(b), py = (float)atof(d), ang = 0, spd = 0;
                char e[32] = "", g[32] = "";
                sscanf(line, "%*s %*s %*s %*s %31s %31s", e, g);
                if (e[0]) ang = (float)atof(e) * PI_F / 180.0f;
                if (g[0]) spd = (float)atof(g);
                if (!strcmp(a, "peerrel")) { px += player_x(); py += player_y(); }
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
                p[1] = s_p2_seq++;
                uint16_t ux = (uint16_t)clampf(px * 16.0f, 0, 65535);
                uint16_t uy = (uint16_t)clampf(py * 16.0f, 0, 65535);
                int16_t ivx = (int16_t)(cosf(ang) * spd * 16.0f);
                int16_t ivy = (int16_t)(sinf(ang) * spd * 16.0f);
                int16_t ia = (int16_t)(angdiff(ang, 0) * 10000.0f);
                p[2] = ux & 0xFF; p[3] = ux >> 8;
                p[4] = uy & 0xFF; p[5] = uy >> 8;
                p[6] = (uint16_t)ivx & 0xFF; p[7] = (uint16_t)ivx >> 8;
                p[8] = (uint16_t)ivy & 0xFF; p[9] = (uint16_t)ivy >> 8;
                p[10] = (uint16_t)ia & 0xFF; p[11] = (uint16_t)ia >> 8;
                p[12] = M_SPORTS;
                p[13] = CC_ORANGE;
                p[14] = MPF_IN_CAR | (W.mp.is_host ? 0 : MPF_HOST);
                p[15] = 100;
                p[16] = (uint8_t)((W.mp.mode & 0x0F) | ((W.mp.phase & 0x0F) << 4));
                p[17] = W.mp.round_id;
                p[18] = W.mp.peer_cp;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.05, NULL);
            } else if (!strcmp(a, "p2cp")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
                p[1] = s_p2_seq++;
                uint16_t ux = (uint16_t)clampf(W.mp.px * 16.0f, 0, 65535);
                uint16_t uy = (uint16_t)clampf(W.mp.py * 16.0f, 0, 65535);
                p[2] = ux & 0xFF; p[3] = ux >> 8;
                p[4] = uy & 0xFF; p[5] = uy >> 8;
                p[12] = M_SPORTS; p[13] = CC_ORANGE; p[14] = MPF_IN_CAR; p[15] = 100;
                p[16] = (uint8_t)((W.mp.mode & 0x0F) | ((W.mp.phase & 0x0F) << 4));
                p[17] = W.mp.round_id;
                p[18] = (uint8_t)atoi(b);
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.05, NULL);
            } else if (!strcmp(a, "p2honk")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_HORN;
                p[8] = W.mp.round_id;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.05, NULL);
            } else if (!strcmp(a, "p2bump")) {
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
                p[1] = s_p2_ev++;
                p[2] = MPEV_BUMP;
                p[3] = 10;
                int16_t ix = (int16_t)(40 * 16), iy = 0;
                p[4] = (uint16_t)ix & 0xFF; p[5] = (uint16_t)ix >> 8;
                p[6] = (uint16_t)iy & 0xFF; p[7] = (uint16_t)iy >> 8;
                p[8] = W.mp.round_id;
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.05, NULL);
            } else if (!strcmp(a, "hoststart")) {
                /* Simulate remote Host sending MP_PKT_START to local Guest */
                int mode = atoi(b);
                uint8_t p[MP_PKT_LEN] = {0};
                p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_START);
                p[1] = (uint8_t)(W.mp.round_id + 1);
                p[2] = (uint8_t)mode;
                p[3] = 2; /* warp_guest=1, crown_holder=0 (host) */
                int g = city_place_of(PL_GARAGE, 0);
                int stx = g >= 0 ? city_place[g].tx : 64, sty = g >= 0 ? city_place[g].ty : 64;
                p[4] = (uint8_t)stx; p[5] = (uint8_t)sty; p[6] = DIR_E;
                if (mode == MP_MODE_RACE) {
                    p[7] = 3;
                    p[8] = (uint8_t)(stx + 4); p[9] = (uint8_t)sty;
                    p[10] = (uint8_t)(stx + 8); p[11] = (uint8_t)sty;
                    p[12] = (uint8_t)(stx + 12); p[13] = (uint8_t)sty;
                }
                sim_mp_push_rx(p, MP_PKT_LEN);
                run(0.05, NULL);
            } else if (!strcmp(a, "warpcp")) {
                /* Warp local player onto the current MP race checkpoint */
                if (W.mp.my_cp < W.mp.ncp) {
                    game_post_simple(EV_WARP, W.mp.cpx[W.mp.my_cp], W.mp.cpy[W.mp.my_cp]);
                    run(0.06, NULL);
                }
            } else if (!strcmp(a, "host")) {
                game_post_simple(EV_MP, MP_CMD_HOST, 0);
                run(0.05, NULL);
            } else if (!strcmp(a, "join")) {
                game_post_simple(EV_MP, MP_CMD_JOIN, 0);
                run(0.05, NULL);
            } else if (!strcmp(a, "auto")) {
                game_post_simple(EV_MP, MP_CMD_AUTO, 0);
                run(0.05, NULL);
            } else if (!strcmp(a, "mode")) {
                game_post_simple(EV_MP, MP_CMD_MODE, atoi(b));
                run(0.05, NULL);
            } else if (!strcmp(a, "off")) {
                game_post_simple(EV_MP, MP_CMD_OFF, 0);
                run(0.05, NULL);
            } else {
                printf("line %d: unknown mp cmd %s\n", ln, a);
                s_fail++;
            }
        } else if (!strcmp(cmd, "gyroflip")) {   /* the simulated gyro reads the other way round */
            s_gyro_sign = -s_gyro_sign;
        } else if (!strcmp(cmd, "mark")) {
            s_mark = W.in_car ? W.cars[W.car].a : W.pa;
        } else if (!strcmp(cmd, "seed")) {
            sim_seed((uint32_t)strtoul(a, NULL, 0));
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
        } else if (!strcmp(cmd, "status")) {
            char s[400];
            game_status(s, sizeof(s));
            printf("[%7.2f] %s\n", sim_t, s);
        } else if (!strcmp(cmd, "waituntil")) {   /* waituntil FIELD OP V MAXS */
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

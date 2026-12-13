// Ring Road: the rules. Modes (title, play, pause, down), the player on foot and at the wheel, the
// camera, heat and the police response, jobs, cash and the multiplier, saving. See DESIGN.md.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "help.h"

world_t W;

#define STEP (1.0f / 60)
#define SAVE_MAGIC 0x31445252u   /* "RRD1" */

typedef struct {
    uint32_t magic;
    uint8_t mult, steer, sound, won;
    int32_t cash, earned;
    uint16_t jobs;
    uint16_t pad;
} save_t;

/* ------------------------------------------------------------------ events */

#define QN 32
static game_ev_t s_q[QN];
static int s_qh, s_qt;
static float s_acc;
static bool s_reversing;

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

static void level_here(void);

/* ------------------------------------------------------------------ words */

static void say(const char *text)
{
    if (W.sound) plat_say(text);
    plat_log("say: %s", text);
}

static void banner(const char *text, const char *sub, float secs)
{
    snprintf(W.banner, sizeof(W.banner), "%s", text);
    snprintf(W.sub, sizeof(W.sub), "%s", sub ? sub : "");
    W.banner_t = secs;
}

static void big(const char *text, uint8_t col, float secs)
{
    snprintf(W.big, sizeof(W.big), "%s", text);
    W.big_col = col;
    W.big_t = secs;
}

void game_say(const char *text) { say(text); }
void game_banner(const char *text, const char *sub, float secs) { banner(text, sub, secs); }
void game_big(const char *text, uint8_t col, float secs) { big(text, col, secs); }

static const char *money(int32_t v)
{
    static char b[4][16];
    static int k;
    char *o = b[k++ & 3];
    char raw[12];
    snprintf(raw, sizeof(raw), "%ld", (long)(v < 0 ? -v : v));
    int n = (int)strlen(raw), j = 0;
    if (v < 0) o[j++] = '-';
    o[j++] = '$';
    for (int i = 0; i < n; i++) {
        o[j++] = raw[i];
        if ((n - i - 1) % 3 == 0 && i < n - 1) o[j++] = ',';
    }
    o[j] = 0;
    return o;
}

/* ------------------------------------------------------------------ save */

static void save(void)
{
    save_t s = {SAVE_MAGIC, W.mult, W.steer_mode, W.sound, W.won, W.cash, W.earned, W.jobs_done, 0};
    plat_save(&s, sizeof(s));
    W.dirty = false;
    W.save_t = 0;
}

static void load(void)
{
    save_t s;
    W.cash = 0, W.earned = 0, W.mult = 1, W.sound = 2, W.steer_mode = 0, W.jobs_done = 0, W.won = 0;
    if (plat_load(&s, sizeof(s)) == sizeof(s) && s.magic == SAVE_MAGIC) {
        W.cash = s.cash, W.earned = s.earned, W.mult = s.mult < 1 ? 1 : s.mult > 5 ? 5 : s.mult;
        W.steer_mode = s.steer % 3, W.sound = s.sound > 2 ? 2 : s.sound, W.won = s.won, W.jobs_done = s.jobs;
        plat_log("loaded: %s x%d, %d jobs", money(W.cash), W.mult, W.jobs_done);
    }
    plat_set_volume_mode(W.sound);
}

/* ------------------------------------------------------------------ heat */

static void heat_up(void)
{
    static const char *const LINES[6] = {"", "A cop saw that.", "Two cars on you.", "Roadblocks ahead.",
                                         "They want you bad.", "Every cop in town."};
    W.unseen = 0;
    W.heat_flash = 1.5f;
    plat_sfx(SFX_HEAT);
    say(LINES[W.heat]);
    if (W.heat >= 3 && W.block_t > 6) W.block_t = 6;
    plat_log("heat %d", W.heat);
}

void game_crime(int kind, float x, float y)
{
    if (W.mode != MODE_PLAY) return;
    bool seen = police_sees(x, y);
    int before = W.heat;
    switch (kind) {
    case CR_JACK: if (seen && W.heat < 1) W.heat = 1; break;
    case CR_JACK_COP: if (W.heat < 2) W.heat = 2; break;
    case CR_HIT_PED: if (seen && W.heat < 2) W.heat++; break;
    case CR_RAM_COP: if (W.heat < 4) W.heat++; break;
    case CR_WRECK_COP: if (W.heat < 5) W.heat++; break;
    }
    if (W.heat > before) heat_up();
}

static void clear_heat(void)
{
    W.heat = 0;
    W.unseen = 0;
    W.caught_t = 0;
}

void game_clear_heat(void)
{
    clear_heat();
    for (int i = 0; i < MAX_CARS; i++)
        if (W.cars[i].used && W.cars[i].role == R_POLICE && W.cars[i].ai != AI_LANE) car_free(i);
}

void game_award_cash(int32_t amount)
{
    if (amount <= 0) return;
    W.cash += amount;
    W.earned += amount;
    W.dirty = true;
    if (!W.won && W.cash >= GOAL_CASH) {
        W.won = 1;
        big("CITY IS YOURS", P_GOLD, 5);
        say("Fifty grand. The city is yours. Keep driving.");
    }
    save();
}

/* ------------------------------------------------------------------ jobs */

static const char *const JOB_NAMES[J_COUNT] = {"", "COURIER", "RACE", "BOOST", "TAKEDOWN", "GETAWAY"};
static const char *const COLOUR_NAMES[CC_COUNT] = {"RED", "BLUE", "YELLOW", "GREEN", "WHITE", "BLACK", "ORANGE",
                                                   "PURPLE", "TEAL"};

static float tier_k(int tier) { return tier == 0 ? 1.0f : tier == 1 ? 1.6f : 2.4f; }

static void place_xy(int pl, float *x, float *y)
{
    *x = city_place[pl].tx * TS + TS / 2;
    *y = city_place[pl].ty * TS + TS / 2;
}

static void job_end(void)
{
    job_t *J = &W.job;
    if (J->car >= 0 && W.cars[J->car].used && !(W.in_car && W.car == J->car)) {
        car_t *c = &W.cars[J->car];
        if (c->role == R_TARGET) c->role = c->driver ? R_TRAFFIC : R_PARKED;
    }
    memset(J, 0, sizeof(*J));
    J->car = -1;
    J->beacon = -1;
    W.beacon_cool = 5;
}

void game_cancel_job(void)
{
    if (W.job.type) job_end();
}

static void job_fail(const char *why, const char *line)
{
    if (!W.job.type) return;
    plat_sfx(SFX_FAIL);
    banner("JOB FAILED", why, 3);
    say(line);
    plat_log("job failed: %s", why);
    job_end();
}

static void job_done(void)
{
    job_t *J = &W.job;
    int32_t pay = J->pay * W.mult;
    if (J->type == J_BOOST && J->car >= 0) {
        const car_t *c = &W.cars[J->car];
        pay = (int32_t)(pay * clampf(c->hp / MODELS[c->model].hp, 0.25f, 1));
    }
    W.cash += pay;
    W.earned += pay;
    if (W.mult < 5) W.mult++;
    W.jobs_done++;
    clear_heat();
    char sub[24];
    snprintf(sub, sizeof(sub), "+%s  NOW X%d", money(pay), W.mult);
    banner("JOB DONE", sub, 3.5f);
    big("PAID", P_CASH, 1.5f);
    plat_sfx(SFX_DONE);
    plat_log("job done: %s %s, %s x%d", JOB_NAMES[J->type], money(pay), money(W.cash), W.mult);
    /* a delivered car stays at the garage: step out */
    if (J->type == J_BOOST && W.in_car && W.car == J->car) {
        car_t *c = &W.cars[W.car];
        W.in_car = false;
        W.px = c->x - sinf(c->a) * 0, W.py = c->y;
        float sx = -sinf(c->a), sy = cosf(c->a), h = MODELS[c->model].wid * 0.5f + 5;
        W.px = c->x - sx * h, W.py = c->y - sy * h;
        if (city_solid_at(W.px, W.py)) W.px = c->x + sx * h, W.py = c->y + sy * h;
        c->role = R_PARKED, c->driver = 0;
    }
    job_end();
    if (!W.won && W.cash >= GOAL_CASH) {
        W.won = 1;
        big("CITY IS YOURS", P_GOLD, 5);
        say("Fifty grand. The city is yours. Keep driving.");
    } else {
        static const char *const LINES[] = {"Job done. Nice driving.", "Paid in full.", "Clean work.", "Good. Come back for more."};
        say(LINES[W.jobs_done % 4]);
    }
    save();
}

static bool pick_goal(int fx, int fy, int dmin, int dmax, int16_t *gx, int16_t *gy)
{
    for (int k = 0; k < 20; k++) {
        int x, y;
        if (!city_random_walk(fx, fy, dmin, dmax, plat_rand, &x, &y)) continue;
        bool lane = false;
        for (int d = 0; d < 4; d++) lane |= (city_info(x + DIR_DX[d], y + DIR_DY[d]) & RI_LANE) != 0;
        if (!lane) continue;
        *gx = (int16_t)x, *gy = (int16_t)y;
        return true;
    }
    return false;
}

static void job_start(int beacon, int force_type)
{
    const place_t *P = &city_place[beacon];
    int tier = P->tier;
    if (force_type <= 0 && ((tier == 1 && W.mult < 2) || (tier == 2 && W.mult < 4))) {
        if (W.warn_cool <= 0) {
            banner(tier == 1 ? "YELLOW JOBS: X2" : "RED JOBS: X4", "FINISH EASIER JOBS FIRST", 3);
            say(tier == 1 ? "Come back at times two." : "Come back at times four.");
            W.warn_cool = 8;
        }
        return;
    }
    job_t *J = &W.job;
    memset(J, 0, sizeof(*J));
    J->car = -1;
    J->beacon = (int8_t)beacon;
    J->tier = (uint8_t)tier;
    J->type = (uint8_t)(force_type > 0 ? force_type : 1 + (beacon + W.jobs_done) % 5);
    float k = tier_k(tier);
    char line[120];
    switch (J->type) {
    case J_COURIER: {
        if (!pick_goal(P->tx, P->ty, 28, 50, &J->gx, &J->gy)) { J->type = 0; return; }
        float d = sqrtf(dist2(J->gx, J->gy, P->tx, P->ty)) * TS;
        J->timer = 12 + d * 1.35f / (60 + tier * 6);   /* roads are about 1.3x the straight line */
        J->pay = (int32_t)((300 + d * 0.5f) * k);
        const char *dn = city_district_name(city_district(J->gx, J->gy));
        snprintf(J->what, sizeof(J->what), "TO %s", dn);
        snprintf(line, sizeof(line), "Courier job. Get this parcel to %s. You have %d seconds.", dn, (int)J->timer);
        break;
    }
    case J_RACE: {
        int x = P->tx, y = P->ty;
        float total = 0;
        J->ncp = 0;
        for (int i = 0; i < 6; i++) {
            int nx, ny;
            if (!city_random_lane(x, y, 9, 16, plat_rand, &nx, &ny)) break;
            total += sqrtf(dist2(nx, ny, x, y)) * TS;
            J->cpx[i] = (int16_t)nx, J->cpy[i] = (int16_t)ny;
            J->ncp++;
            x = nx, y = ny;
        }
        if (J->ncp < 3) { J->type = 0; return; }
        J->timer = 10 + total * 1.4f / (62 + tier * 6);
        J->pay = (int32_t)(1200 * k);
        snprintf(J->what, sizeof(J->what), "%d CHECKPOINTS", J->ncp);
        snprintf(line, sizeof(line), "Race. Hit all %d checkpoints in %d seconds.", J->ncp, (int)J->timer);
        break;
    }
    case J_BOOST: {
        int m = tier == 2 ? M_SPORTS : (rndi(2) ? M_SPORTS : M_VAN);
        int col = rndi(CC_COUNT);
        J->car = (int8_t)car_spawn_lane(m, col, R_TARGET, 12, 22);
        if (J->car < 0) { J->type = 0; return; }
        J->pay = (int32_t)(2000 * k);
        snprintf(J->what, sizeof(J->what), "%s %s", COLOUR_NAMES[col], MODELS[m].name);
        snprintf(line, sizeof(line), "Boost job. Bring me a %s %s. Do not scratch it.", COLOUR_NAMES[col],
                 m == M_SPORTS ? "sports car" : "van");
        break;
    }
    case J_TAKEDOWN: {
        int m = tier == 2 ? M_SPORTS : M_VAN;
        J->car = (int8_t)car_spawn_lane(m, CC_PURPLE, R_TARGET, 12, 20);
        if (J->car < 0) { J->type = 0; return; }
        J->timer = 120;
        J->pay = (int32_t)(2500 * k);
        snprintf(J->what, sizeof(J->what), "WRECK THE %s", m == M_SPORTS ? "PURPLE CAR" : "PURPLE VAN");
        snprintf(line, sizeof(line), "Takedown. Wreck the purple %s before it gets away.", m == M_SPORTS ? "car" : "van");
        break;
    }
    case J_GETAWAY: {
        int b = city_place_of(PL_BANK, 0);
        if (b < 0) { J->type = 0; return; }
        J->gx = city_place[b].tx, J->gy = city_place[b].ty;
        J->pay = (int32_t)(3000 * k);
        snprintf(J->what, sizeof(J->what), "PICK UP AT THE BANK");
        snprintf(line, sizeof(line), "Getaway job. The crew is at the bank. Bring a car.");
        break;
    }
    }
    char head[30];
    snprintf(head, sizeof(head), "%s %s", tier == 0 ? "" : tier == 1 ? "YELLOW" : "RED", JOB_NAMES[J->type]);
    banner(head[0] == ' ' ? head + 1 : head, J->what, 4);
    say(line);
    plat_sfx(SFX_JOB);
    plat_log("job start: %s tier %d, pay %ld", JOB_NAMES[J->type], tier, (long)J->pay);
}

/** Where the target pointer points; false when there is nothing to point at. */
bool game_target(float *x, float *y)
{
    if (mp_target(x, y)) return true;
    job_t *J = &W.job;
    int g = city_place_of(PL_GARAGE, 0);
    switch (J->type) {
    case J_COURIER: *x = J->gx * TS + TS / 2, *y = J->gy * TS + TS / 2; return true;
    case J_RACE:
        if (J->cp >= J->ncp) return false;
        *x = J->cpx[J->cp] * TS + TS / 2, *y = J->cpy[J->cp] * TS + TS / 2;
        return true;
    case J_BOOST:
        if (J->stage == 1 && W.in_car && W.car == J->car && g >= 0) { place_xy(g, x, y); return true; }
        if (J->car < 0) return false;
        *x = W.cars[J->car].x, *y = W.cars[J->car].y;
        return true;
    case J_TAKEDOWN:
        if (J->car < 0) return false;
        *x = W.cars[J->car].x, *y = W.cars[J->car].y;
        return true;
    case J_GETAWAY:
        if (J->stage == 1 && g >= 0) { place_xy(g, x, y); return true; }
        *x = J->gx * TS + TS / 2, *y = J->gy * TS + TS / 2;
        return true;
    }
    return false;
}

static bool near_place(int pl, float r)
{
    float x, y;
    place_xy(pl, &x, &y);
    return dist2(x, y, player_x(), player_y()) < r * r;
}

static float player_speed(void) { return W.in_car ? car_speed(&W.cars[W.car]) : W.pspeed; }

static void job_update(float dt)
{
    job_t *J = &W.job;
    if (W.beacon_cool > 0) W.beacon_cool -= dt;
    if (W.warn_cool > 0) W.warn_cool -= dt;
    if (!J->type) {
        W.near_beacon = -1;
        if (W.mp.linked) return;   /* solo beacons paused while linked in multiplayer */
        for (int i = 0; i < city_nplace; i++) {
            if (city_place[i].kind != PL_BEACON || !near_place(i, 14)) continue;
            W.near_beacon = (int8_t)i;
            if (W.beacon_cool <= 0 && player_speed() < 45) job_start(i, 0);
        }
        return;
    }
    if (J->timer > 0 && !W.god) {   /* the test cheat also stops the clock */
        J->timer -= dt;
        if (J->timer <= 0) { job_fail("OUT OF TIME", "Too slow. Job is off."); return; }
    }
    float px = player_x(), py = player_y();
    int garage = city_place_of(PL_GARAGE, 0);
    switch (J->type) {
    case J_COURIER:
        if (dist2(px, py, J->gx * TS + TS / 2, J->gy * TS + TS / 2) < 16 * 16) job_done();
        break;
    case J_RACE:
        if (J->cp < J->ncp && dist2(px, py, J->cpx[J->cp] * TS + TS / 2, J->cpy[J->cp] * TS + TS / 2) < 22 * 22) {
            J->cp++;
            plat_sfx(SFX_CHECK);
            if (J->cp >= J->ncp) job_done();
        }
        break;
    case J_BOOST:
        if (J->car < 0 || !W.cars[J->car].used) { job_fail("THE CAR IS GONE", "The car is gone."); break; }
        if (J->stage == 0 && W.in_car && W.car == J->car) {
            J->stage = 1;
            banner("GOT IT", "BRING IT TO THE GARAGE", 3);
            say("Got it. Bring it to the garage.");
        }
        if (J->stage == 1 && W.in_car && W.car == J->car && garage >= 0 && near_place(garage, 16) && player_speed() < 35)
            job_done();
        break;
    case J_TAKEDOWN:
        if (J->car < 0 || !W.cars[J->car].used) job_fail("IT GOT AWAY", "It got away.");
        break;
    case J_GETAWAY:
        if (J->stage == 0 && W.in_car && near_place(city_place_of(PL_BANK, 0), 18) && player_speed() < 30) {
            J->stage = 1;
            int want = J->tier ? 4 : 3;
            if (W.heat < want) {
                W.heat = (uint8_t)want;
                W.unseen = 0;
                W.heat_flash = 1.5f;
                plat_sfx(SFX_HEAT);
                W.block_t = 5;
            }
            banner("ALARM!", "GET THE CREW TO THE GARAGE", 3.5f);
            say("Alarm! Get us to the garage. Lose them if you can.");
        } else if (J->stage == 1 && W.in_car && garage >= 0 && near_place(garage, 18)) {
            job_done();
        }
        break;
    }
}

/* ------------------------------------------------------------------ the player */

/* Where the player wants to go: angle (screen = world axes) and 0..1, from touch or tilt.
 * Returns false with no input; mag 0 = hold still / brake (a finger in the middle). */
static bool control(float *ang, float *mag)
{
    if (W.touch) {
        float dx = W.tx - LC, dy = W.ty - LC, d = sqrtf(dx * dx + dy * dy);
        if (d < 9) { *mag = 0; *ang = 0; return true; }
        *ang = atan2f(dy, dx);
        *mag = clampf((d - 9) / 42, 0.35f, 1);
        return true;
    }
    if (W.steer_mode == STEER_TILT && W.tilt_valid) {
        float vx = W.gx - W.gx0, vy = W.gy - W.gy0, m = sqrtf(vx * vx + vy * vy);
        if (m < 0.05f) return false;   /* about 3 degrees of dead zone */
        *ang = atan2f(vy, vx);
        *mag = clampf((m - 0.05f) / 0.37f, 0.3f, 1);   /* full at about 25 degrees */
        return true;
    }
    return false;
}

static bool solid_circle(float x, float y, float r)
{
    return city_solid_at(x - r, y - r) || city_solid_at(x + r, y - r) || city_solid_at(x - r, y + r) ||
           city_solid_at(x + r, y + r);
}

#define TRAIL 6               /* half-second samples: 3 s */
static float s_trail[TRAIL][2];   /* where the player's car was, for the stuck check */
static int s_trail_n;
static float s_trail_t;

/* The nearest free lane to the player's car (not where it is now), with nobody parked on it. */
static void rescue_car(void)
{
    car_t *c = &W.cars[W.car];
    int ctx = (int)c->x >> TSH, cty = (int)c->y >> TSH, best = -1;
    float bd = 1e30f;
    for (int ty = cty - 8; ty <= cty + 8; ty++)
        for (int tx = ctx - 8; tx <= ctx + 8; tx++) {
            if (!(city_info(tx, ty) & RI_LANE) || !city_is_road(city_tile(tx, ty))) continue;
            float x = tx * TS + TS / 2, y = ty * TS + TS / 2, d = dist2(x, y, c->x, c->y);
            if (d >= bd || d < 12 * 12) continue;
            bool clear = true;
            for (int k = 0; k < MAX_CARS && clear; k++)
                if (k != W.car && W.cars[k].used && dist2(x, y, W.cars[k].x, W.cars[k].y) < 20 * 20) clear = false;
            if (clear) bd = d, best = ty * MAP_N + tx;
        }
    if (best < 0) return;
    int tx = best % MAP_N, ty = best / MAP_N;
    float td = W.job.car >= 0 && W.job.car != W.car ? sqrtf(dist2(W.cars[W.job.car].x, W.cars[W.job.car].y, c->x, c->y)) : -1;
    fx_add(FX_SMOKE, c->x, c->y, 0.8f, 0);
    c->x = tx * TS + TS / 2, c->y = ty * TS + TS / 2;
    c->a = ((city_info(tx, ty) & RI_DIR) - 1) * (PI_F / 2);
    c->vx = c->vy = 0, c->steer = 0;
    fx_add(FX_SMOKE, c->x, c->y, 0.8f, 0);
    W.rescues++;
    banner("BACK ON THE ROAD", "", 1.5f);
    plat_sfx(SFX_THUD);
    plat_log("unstuck: car put on the road at %d,%d (target %.0f px away)", tx, ty, td);
}

/* On foot inside something solid (thrown from a car into a corner): step to the nearest open tile. */
static void free_spot(void)
{
    int ptx = (int)W.px >> TSH, pty = (int)W.py >> TSH;
    for (int r = 0; r < 12; r++)
        for (int ty = pty - r; ty <= pty + r; ty++)
            for (int tx = ptx - r; tx <= ptx + r; tx++) {
                if (abs(tx - ptx) != r && abs(ty - pty) != r) continue;
                if (!city_drivable(tx, ty)) continue;
                W.px = tx * TS + TS / 2, W.py = ty * TS + TS / 2;
                return;
            }
}

static void foot_step(float dt)
{
    if (solid_circle(W.px, W.py, 2)) free_spot();
    s_trail_n = 0;
    if (W.pdown > 0) {
        W.pdown -= dt;
        W.pspeed = 0;
        return;
    }
    float ang, mag;
    bool want = control(&ang, &mag);
    float spd = 0;
    if (want && mag > 0) {
        bool run = W.boot && W.t - W.boot_t0 > 0.25f;
        spd = (run ? 56 : 34) * mag;
        W.pa = ang;
    }
    float nx = W.px + cosf(W.pa) * spd * dt, ny = W.py + sinf(W.pa) * spd * dt;
    if (!solid_circle(nx, W.py, 3)) W.px = nx;
    if (!solid_circle(W.px, ny, 3)) W.py = ny;
    W.pspeed = spd;
    if (W.php < 100) W.php = fminf(100, W.php + dt * 4);
    /* cars run you over */
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *c = &W.cars[i];
        if (!c->used) continue;
        float dx = W.px - c->x, dy = W.py - c->y;
        if (fabsf(dx) + fabsf(dy) > 20) continue;
        float ca = cosf(c->a), sa = sinf(c->a), lu = dx * ca + dy * sa, lv = -dx * sa + dy * ca;
        if (fabsf(lu) > MODELS[c->model].len * 0.5f + 2 || fabsf(lv) > MODELS[c->model].wid * 0.5f + 2) continue;
        float v = car_speed(c);
        float s = lv >= 0 ? 1 : -1;
        W.px += -sa * s * 2, W.py += ca * s * 2;   /* pushed aside */
        if (v > 25 && W.pdown <= 0) {
            game_player_hit(v * 0.45f);
            W.px += c->vx * 0.15f, W.py += c->vy * 0.15f;
            if (solid_circle(W.px, W.py, 3)) W.px = c->x - sa * s * 10, W.py = c->y + ca * s * 10;
        }
    }
}

static void drive_step(float dt)
{
    car_t *c = &W.cars[W.car];
    if (mp_frozen()) {
        c->thr = 0;
        c->steer = 0;
        c->hand = true;
        c->vx *= 0.8f;
        c->vy *= 0.8f;
        s_trail_n = 0;
        return;
    }
    float ang, mag;
    bool want = control(&ang, &mag);
    float ca = cosf(c->a), sa = sinf(c->a), vf = c->vx * ca + c->vy * sa;
    float steer = 0, thr = 0;
    if (want && mag > 0) {
        float err = angdiff(ang, c->a);
        if (!s_reversing && fabsf(err) > 2.0f && vf < 25) s_reversing = true;
        if (s_reversing && fabsf(err) < 1.2f) s_reversing = false;
        if (s_reversing) {
            thr = -0.85f * mag;
            steer = err > 0 ? -1 : 1;
        } else if (fabsf(err) > 2.0f) {
            thr = -1;
            steer = err > 0 ? 1 : -1;
        } else {
            steer = clampf(err * 2.4f, -1, 1);
            thr = mag * (fabsf(err) > 1.0f ? 0.5f : 1.0f);
        }
    } else if (want) {
        thr = vf > 3 ? -1 : vf < -3 ? 1 : 0;
        s_reversing = false;
    } else {
        s_reversing = false;
    }
    if (W.steer_mode == STEER_GYRO && W.tilt_valid) {
        /* the board is the wheel; a finger is the pedals: top half gas, bottom half brake then reverse */
        steer = wheel_steer();
        s_reversing = false;
        if (W.touch) thr = W.ty < LC ? clampf((LC - W.ty) / 30.0f, 0.45f, 1) : vf > 3 ? -1 : -0.85f;
        else thr = 0;
    }
    if (c->hp <= 0) thr = 0;
    float ds = steer - c->steer, lim = dt * (W.steer_mode == STEER_GYRO ? 12 : 7);
    c->steer += clampf(ds, -lim, lim);
    c->thr = thr;
    c->hand = W.boot && W.t - W.boot_t0 > 0.25f;
    /* pressing on, up against a wall or a car, and less than 24 px from where the car was 3 s ago
     * (bouncing off a wall, scraping along it, wedged between cars): back onto the road. Where it
     * was is sampled every half second. Pushing the job's target is not being stuck, and a cop
     * right next to you catches you first, at 2 s. */
    if (fabsf(thr) < 0.3f || c->hp <= 0 || W.t - W.blocked_t > 0.5f) {
        s_trail_n = 0, s_trail_t = 0;
    } else if ((s_trail_t += dt) >= 0.5f) {
        s_trail_t -= 0.5f;
        int k = s_trail_n % TRAIL;
        if (s_trail_n >= TRAIL && dist2(c->x, c->y, s_trail[k][0], s_trail[k][1]) < 24 * 24 &&
            (W.caught_t < 0.05f || W.god)) {
            rescue_car();
            s_trail_n = 0;
        } else {
            s_trail[k][0] = c->x, s_trail[k][1] = c->y;
            s_trail_n++;
        }
    }
}

static void enter_or_exit(void)
{
    if (W.mode != MODE_PLAY || W.pdown > 0) return;
    if (W.in_car) {
        car_t *c = &W.cars[W.car];
        if (car_speed(c) > 30) {
            if (W.mp.linked) mp_honk();
            return;
        }
        float sx = -sinf(c->a), sy = cosf(c->a), h = MODELS[c->model].wid * 0.5f + 5;
        float ex = c->x - sx * h, ey = c->y - sy * h;
        if (solid_circle(ex, ey, 3)) ex = c->x + sx * h, ey = c->y + sy * h;
        if (solid_circle(ex, ey, 3)) return;
        W.in_car = false;
        W.px = ex, W.py = ey, W.pa = c->a;
        c->role = R_PARKED, c->driver = 0, c->thr = 0, c->hand = true;
        plat_sfx(SFX_DOOR);
        return;
    }
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (!c->used || c->hp <= 0 || c->fire > 0 || c->role == R_WRECK) continue;
        float reach = MODELS[c->model].len * 0.5f + 14, d2 = dist2(c->x, c->y, W.px, W.py);
        if (d2 >= reach * reach) continue;
        if (i == W.job.car && W.job.type == J_BOOST) d2 *= 0.1f;   /* the car you came for wins */
        if (d2 < bd) { bd = d2; best = i; }
    }
    if (best < 0) return;
    car_t *c = &W.cars[best];
    if (c->driver) {
        float sx = -sinf(c->a), sy = cosf(c->a);
        int p = ped_spawn(c->x - sx * 9, c->y - sy * 9, PS_FLEE);
        if (p >= 0) {
            W.peds[p].a = atan2f(W.peds[p].y - W.py, W.peds[p].x - W.px);
            W.peds[p].t = 3;
        }
        game_crime(c->role == R_POLICE ? CR_JACK_COP : CR_JACK, c->x, c->y);
    }
    c->role = R_PLAYER;
    c->driver = 1;
    c->ai = AI_IDLE;
    c->hand = false;
    W.in_car = true;
    W.car = best;
    s_reversing = false;
    plat_sfx(SFX_DOOR);
}

void game_player_hit(float impact)
{
    if (W.mode != MODE_PLAY || W.god) return;
    if (impact >= 999 || !W.in_car) {
        W.php -= impact;
        if (W.php <= 0 || impact >= 999) {
            W.mode = MODE_DOWN, W.mode_t = 0, W.down_kind = 1;
            int32_t loss = W.cash / 10;
            W.cash -= loss;
            big("WRECKED", P_FIRE, 3);
            char sub[24];
            snprintf(sub, sizeof(sub), "-%s", money(loss));
            banner("", sub, 3);
            say("Wrecked. The clinic takes ten percent.");
            plat_sfx(SFX_FAIL);
            if (W.job.type) { plat_log("job failed: wrecked"); job_end(); }
        } else {
            W.pdown = 1.0f;
            plat_sfx(SFX_THUD);
        }
    }
}

void game_car_wrecked(int i, int by)
{
    car_t *c = &W.cars[i];
    if (c->role == R_POLICE && W.in_car && by == W.car) game_crime(CR_WRECK_COP, c->x, c->y);
    if (i == W.job.car && W.job.type == J_TAKEDOWN && W.mode == MODE_PLAY) {
        job_done();
        return;
    }
    if (i == W.job.car && W.job.type == J_BOOST && W.mode == MODE_PLAY) job_fail("THE CAR IS WRECKED", "You wrecked my car.");
    if (W.in_car && i == W.car && W.mode == MODE_PLAY) {
        banner("ON FIRE!", "GET OUT: TAP BOOT", 3);
        say("Get out!");
    }
}

void game_ped_hit(int by)
{
    if (W.in_car && by == W.car) {
        plat_sfx(SFX_THUD);
        game_crime(CR_HIT_PED, W.cars[by].x, W.cars[by].y);
    }
}

static void caught(void)
{
    W.mode = MODE_DOWN, W.mode_t = 0, W.down_kind = 0;
    W.mult = W.mult > 1 ? W.mult / 2 : 1;
    big("CAUGHT", P_HEAT_B, 3);
    char sub[24];
    snprintf(sub, sizeof(sub), "MULTIPLIER NOW X%d", W.mult);
    banner("", sub, 3);
    say("Caught. They halved your multiplier.");
    plat_sfx(SFX_FAIL);
    if (W.job.type) { plat_log("job failed: caught"); job_end(); }
    plat_log("caught");
}

static void respawn(void)
{
    int pl = city_place_of(W.down_kind ? PL_CLINIC : PL_PRECINCT, 0);
    if (pl < 0) pl = city_place_of(PL_GARAGE, 0);
    float x = W.px, y = W.py;
    if (pl >= 0) place_xy(pl, &x, &y);
    if (W.in_car) {
        car_t *c = &W.cars[W.car];
        if (c->role == R_PLAYER) c->role = c->hp > 0 ? R_PARKED : R_WRECK;
        c->driver = 0;
    }
    for (int i = 0; i < MAX_CARS; i++)
        if (W.cars[i].used && W.cars[i].role == R_POLICE) car_free(i);
    W.in_car = false;
    W.px = x, W.py = y, W.php = 100, W.pdown = 0;
    clear_heat();
    W.mode = MODE_PLAY, W.mode_t = 0;
    W.cx = x, W.cy = y;
    save();
}

/* ------------------------------------------------------------------ heat, each step */

static void heat_update(float dt)
{
    if (W.heat_flash > 0) W.heat_flash -= dt;
    police_update(dt);
    if (W.heat == 0) { W.caught_t = 0; return; }
    if (W.seen) W.unseen = 0;
    else W.unseen += dt;
    static const float CLEAR[6] = {0, 10, 20, 40, 1e9f, 1e9f};
    if (W.unseen > CLEAR[W.heat]) {
        W.heat--;
        W.unseen = 0;
        if (W.heat == 0) {
            banner("LOST THEM", "", 2.5f);
            say("You lost them.");
            plat_sfx(SFX_LOST);
        }
    }
    /* caught: stopped with a cop car right on you */
    bool close = false;
    float px = player_x(), py = player_y(), r = W.in_car ? 24 : 26;
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (c->used && c->role == R_POLICE && c->driver && c->hp > 0 && dist2(c->x, c->y, px, py) < r * r) close = true;
    }
    if (close && player_speed() < 14) W.caught_t += dt;
    else W.caught_t = fmaxf(0, W.caught_t - dt * 1.5f);
    if (W.caught_t > (W.in_car ? 2.0f : 1.0f) && !W.god) caught();
}

/* ------------------------------------------------------------------ paint shops, cash drops */

static void paint_update(float dt)
{
    if (W.paint_t < 0) { W.paint_t += dt; return; }
    if (!W.in_car) { W.paint_t = 0; return; }
    car_t *c = &W.cars[W.car];
    int tx = (int)c->x >> TSH, ty = (int)c->y >> TSH;
    int pl = city_tile(tx, ty) == T_PAD ? city_info(tx, ty) - 1 : -1;
    if (pl < 0 || city_place[pl].kind != PL_PAINT || car_speed(c) > 25) { W.paint_t = 0; return; }
    W.paint_t += dt;
    if (W.paint_t < 0.6f) return;
    W.paint_t = -5;
    if (W.heat == 0) {
        banner("PAINT SHOP", "NO HEAT: NOTHING TO HIDE", 2.5f);
        return;
    }
    int32_t cost = 250 * W.heat;
    char sub[24];
    if (W.cash < cost) {
        snprintf(sub, sizeof(sub), "NEED %s", money(cost));
        banner("PAINT SHOP", sub, 2.5f);
        say("No cash, no paint.");
        return;
    }
    W.cash -= cost;
    c->colour = (uint8_t)((c->colour + 1 + rndi(CC_COUNT - 1)) % CC_COUNT);
    clear_heat();
    snprintf(sub, sizeof(sub), "-%s  HEAT GONE", money(cost));
    banner("FRESH PAINT", sub, 3);
    say("Fresh paint. They will never know.");
    plat_sfx(SFX_PAINT);
    plat_log("paint shop: heat cleared");
}

static void drops_update(float dt)
{
    float px = player_x(), py = player_y();
    for (int i = 0; i < MAX_DROPS; i++) {
        drop_t *d = &W.drops[i];
        if (!d->used) continue;
        if (dist2(d->x, d->y, px, py) > 30.0f * TS * 30.0f * TS) { d->used = 0; continue; }
        if (dist2(d->x, d->y, px, py) < 11 * 11) {
            int32_t v = d->value * W.mult;
            W.cash += v;
            W.earned += v;
            W.dirty = true;
            d->used = 0;
            plat_sfx(SFX_CASH);
            fx_add(FX_TEXT, d->x, d->y - 6, 1.2f, (int16_t)v);
        }
    }
    W.drop_t -= dt;
    if (W.drop_t > 0) return;
    W.drop_t = 12;
    for (int i = 0; i < MAX_DROPS; i++) {
        if (W.drops[i].used) continue;
        int x, y;
        if (!city_random_walk((int)px >> TSH, (int)py >> TSH, 8, 20, plat_rand, &x, &y)) return;
        W.drops[i] = (drop_t){1, x * TS + TS / 2.0f, y * TS + TS / 2.0f, (int16_t)(50 * (1 + rndi(4)))};
        return;
    }
}

/* ------------------------------------------------------------------ camera */

static void camera_follow(float x, float y, float vx, float vy, float zt, float dt)
{
    float lx = vx * 0.4f, ly = vy * 0.4f, l = sqrtf(lx * lx + ly * ly);
    if (l > 45) lx *= 45 / l, ly *= 45 / l;
    float k = 1 - expf(-5 * dt);
    W.cx += (x + lx - W.cx) * k;
    W.cy += (y + ly - W.cy) * k;
    W.z += (zt - W.z) * (1 - expf(-1.5f * dt));
    if (W.shake > 0) W.shake = fmaxf(0, W.shake - dt * 8);
}

static void camera_update(float dt)
{
    if (W.in_car) {
        const car_t *c = &W.cars[W.car];
        float spd = car_speed(c);
        camera_follow(c->x, c->y, c->vx, c->vy, 1.0f - 0.18f * clampf(spd / 140, 0, 1), dt);
    } else {
        /* Slightly closer almost-isometric on-foot zoom so detailed player character & clothing pop! */
        camera_follow(W.px, W.py, 0, 0, 1.32f, dt);
    }
}

/* Roll a fresh stylish randomized street outfit every time the player starts! */
static void randomize_outfit(void)
{
    static const uint8_t JACKETS[8] = {
        CC_RED, CC_TEAL, CC_YELLOW, CC_BLUE, CC_PURPLE, CC_ORANGE, CC_GREEN, CC_BLACK
    };
    static const uint8_t SHIRTS[6] = {
        P_WHITE, P_GOLD, P_HOME, P_PAINT, P_LINE, P_SAND
    };
    static const uint8_t PANTS[5] = {
        P_CAR + CC_BLUE * 2 + 1,   /* dark denim */
        P_CAR + CC_BLACK * 2,      /* charcoal jeans */
        P_SAND_DK,                 /* khaki cargos */
        P_ROAD,                    /* slate chinos */
        P_CAR + CC_GREEN * 2 + 1   /* olive cargos */
    };
    static const uint8_t SHOES[4] = { P_WHITE, P_GOLD, P_HEAT_R, P_HOME };
    static const uint8_t HAIRS[6] = {
        P_HAIR, P_HAIR2, P_CAR + CC_BLACK * 2, P_CAR + CC_RED * 2, P_CAR + CC_BLUE * 2, P_CAR + CC_PURPLE * 2
    };
    W.outfit.jacket = JACKETS[rndi(8)];
    W.outfit.shirt  = SHIRTS[rndi(6)];
    W.outfit.pants  = PANTS[rndi(5)];
    W.outfit.shoes  = SHOES[rndi(4)];
    W.outfit.skin   = (uint8_t)rndi(3);
    W.outfit.hat    = (uint8_t)rndi(5);
    W.outfit.style  = (uint8_t)rndi(4);
    /* Caps/beanies/bandanas can pick bold vibrant colors; natural hair stays classic hair tones */
    W.outfit.hair   = (W.outfit.hat == 0 || W.outfit.hat == 3)
                    ? HAIRS[rndi(3)]
                    : HAIRS[rndi(6)];
}

/* ------------------------------------------------------------------ modes */

static void start_play(void)
{
    randomize_outfit();
    int g = city_place_of(PL_GARAGE, 0);
    float x = 64 * TS, y = 64 * TS;
    if (g >= 0) place_xy(g, &x, &y);
    W.px = x, W.py = y, W.pa = 0, W.php = 100, W.pdown = 0;
    W.in_car = false;
    W.mode = MODE_PLAY, W.mode_t = 0;
    clear_heat();
    memset(&W.job, 0, sizeof(W.job));
    W.job.car = -1, W.job.beacon = -1;
    W.beacon_cool = 2;
    /* your car, parked on the road by the garage */
    if (g >= 0) {
        int gx = city_place[g].tx, gy = city_place[g].ty;
        for (int d = 0; d < 4; d++) {
            int lx = gx + DIR_DX[d], ly = gy + DIR_DY[d], f = city_info(lx, ly);
            if (!(f & RI_LANE)) continue;
            int ld = f & RI_DIR;
            int i = car_spawn(M_SEDAN, CC_TEAL, R_PARKED, lx * TS + TS / 2, ly * TS + TS / 2, (ld - 1) * (PI_F / 2), 0);
            if (i >= 0) W.cars[i].driver = 0;
            break;
        }
    }
    W.cx = x, W.cy = y, W.z = 1.32f;
    level_here();
    banner("RING ROAD", W.cash ? money(W.cash) : "FIND A GREEN BEACON", 3.5f);
    say(W.jobs_done ? "Back on the road." : "Welcome to Ring Road. Steal a car, find a green beacon, get paid.");
    plat_log("play: %s x%d", money(W.cash), W.mult);
}

void game_enter_play(void)
{
    if (W.mode == MODE_TITLE) {
        start_play();
    } else if (W.mode == MODE_PAUSE) {
        plat_hush();
        level_here();
        if (W.dirty) save();
        if (W.menu_from == MODE_TITLE) start_play();
        else W.mode = MODE_PLAY;
        W.touch = false;
    } else if (W.mode == MODE_DARK) {
        start_play();
    }
}

static void pick_attract(void)
{
    for (int k = 0; k < MAX_CARS; k++) {
        int i = (W.attract + 1 + k) % MAX_CARS;
        if (W.cars[i].used && W.cars[i].role == R_TRAFFIC) { W.attract = i; return; }
    }
    W.attract = -1;
}

/* ------------------------------------------------------------------ the menu (PWR) */

/* Where the board is held now counts as level, for tilt and for the gyro wheel. */
static void level_here(void)
{
    W.gx0 = W.gx, W.gy0 = W.gy;
    W.wheel0 = W.wheel_raw, W.wheel = 0;
}

static void open_menu(void)
{
    if (W.mode == MODE_PLAY || W.mode == MODE_TITLE) W.menu_from = W.mode;
    W.menu_anim = W.mode == MODE_DARK ? 1 : 0;   /* slides down over the city; straight up from dark */
    W.mode = MODE_PAUSE;
    W.menu = MENU_MAIN;
    W.touch = false;
    plat_sfx(SFX_TAP);
}

static void close_menu(void)
{
    plat_hush();
    level_here();
    if (W.dirty) save();
    W.mode = W.menu_from == MODE_TITLE ? MODE_TITLE : MODE_PLAY;
    W.touch = false;
    plat_sfx(SFX_TAP);
}

static void help_open(int page)
{
    W.menu = MENU_HELP;
    W.help_page = (uint8_t)page;
    plat_hush();
    if (W.sound) plat_say(HELP[page].say);
}

static void help_step(int d)
{
    int p = W.help_page + d;
    if (p < 0 || p >= HELP_PAGES) {
        plat_hush();
        W.menu = MENU_MAIN;
    } else {
        help_open(p);
    }
}

static void menu_tap(float x, float y)
{
    if (W.menu_anim < 1) return;
    int r = menu_row(x, y);
    switch (W.menu) {
    case MENU_MAIN:
        if (r == 0) { close_menu(); return; }
        else if (r == 1) W.menu = MENU_MAP;
        else if (r == 2) help_open(0);
        else if (r == 3) W.menu = MENU_SET;
        else if (r == 4 && W.job.type && W.menu_from == MODE_PLAY) {
            close_menu();
            job_fail("QUIT", "Job is off.");
            return;
        } else if (r == 4 && !(W.job.type && W.menu_from == MODE_PLAY)) {
            W.menu = MENU_MP;
        } else if (r == 5 && W.job.type && W.menu_from == MODE_PLAY) {
            W.menu = MENU_MP;
        } else return;
        break;
    case MENU_MAP: W.menu = MENU_MAIN; break;
    case MENU_HELP: help_step(x < LC - 20 ? -1 : 1); break;
    case MENU_SET:
        if (r == 0) W.steer_mode = W.steer_mode == STEER_GYRO ? STEER_TOUCH : STEER_GYRO;
        else if (r == 1) W.steer_mode = W.steer_mode == STEER_TILT ? STEER_TOUCH : STEER_TILT;
        else if (r == 2) { W.sound = (uint8_t)((W.sound + 2) % 3); plat_set_volume_mode(W.sound); }
        else if (r == 3) { level_here(); plat_sfx(SFX_CHECK); return; }
        else if (r == 4 && x < LC) { save(); plat_sfx(SFX_TAP); plat_open_library(); return; }
        else if (r == 4) { W.menu = MENU_MAIN; break; }
        else return;
        level_here();
        W.dirty = true;
        save();
        break;
    case MENU_MP:
        if (W.mp.linked) {
            if (r == 0) { close_menu(); return; }
            else if (r == 1) { mp_select_mode((W.mp.mode + 1) % MP_MODE_COUNT); return; }
            else if (r == 2) { mp_meet_up(); return; }
            else if (r == 3) { mp_stop(); break; }
            else if (r == 4) { W.menu = MENU_MAIN; break; }
            else return;
        } else {
            if (r == 0) {
                if (W.mp.state != PLAT_MP_AUTO) mp_auto();
                break;
            } else if (r == 1) {
                if (W.mp.state != PLAT_MP_HOSTING) mp_start(true);
                break;
            } else if (r == 2) {
                if (W.mp.state != PLAT_MP_SCANNING && W.mp.state != PLAT_MP_CONNECTING) mp_start(false);
                break;
            } else if (r == 3) {
                mp_stop();
                break;
            } else if (r == 4) {
                W.menu = MENU_MAIN;
                break;
            } else return;
        }
    }
    plat_sfx(SFX_TAP);
}

/* BOOT in the menu: the next help page, otherwise back a level (and out from the top). */
static void menu_boot(void)
{
    if (W.menu_anim < 1) return;
    if (W.menu == MENU_HELP) help_step(1);
    else if (W.menu == MENU_MAIN) close_menu();
    else { W.menu = MENU_MAIN; plat_sfx(SFX_TAP); }
}

/* The gyro wheel: the turn rate is integrated; while the board is held up enough for gravity to
 * show in the screen's plane, the angle is pulled toward the one gravity gives (so it never
 * drifts); held flat, it eases back to level instead. */
static float s_gsign = 1, s_gvote, s_acc_prev;   /* the gyro's sign, as gravity says it is */

static void wheel_update(const game_motion_t *m, float dt)
{
    float inplane = sqrtf(m->gx * m->gx + m->gy * m->gy), acc = atan2f(-m->gx, m->gy);
    /* held up and turning briskly: gravity's angle must move the way the gyro says. If they keep
     * disagreeing, the gyro is read the other way round (a board mounted differently). */
    if (dt > 0 && inplane > 0.4f && fabsf(m->wz) > 0.5f) {
        float dacc = angdiff(acc, s_acc_prev) / dt;
        if (fabsf(dacc) > 0.5f) s_gvote = clampf(s_gvote + (dacc * m->wz * s_gsign > 0 ? dt : -dt), -1, 1);
        if (s_gvote < -0.4f) {
            s_gsign = -s_gsign, s_gvote = 0;
            plat_log("gyro: reads the other way round; flipped");
        }
    }
    s_acc_prev = acc;
    W.wz = m->wz * s_gsign;
    W.wheel_raw += W.wz * dt;
    if (inplane > 0.25f) {   /* gravity shows in the screen's plane: it says where the wheel is */
        float w = clampf((inplane - 0.25f) / 0.35f, 0, 1);
        W.wheel_raw += angdiff(acc, W.wheel_raw) * w * fminf(1, dt * 3);
    } else {                 /* flat: the gyro alone, easing back to the middle */
        W.wheel_raw -= angdiff(W.wheel_raw, W.wheel0) * fminf(1, dt * 0.15f);
    }
    W.wheel_raw = angdiff(W.wheel_raw, 0);
    W.wheel = angdiff(W.wheel_raw, W.wheel0);
}

static void handle(const game_ev_t *e)
{
    switch (e->type) {
    case EV_TOUCH_DOWN:
        W.touch = true, W.touch_moved = false;
        W.tx = e->x, W.ty = e->y, W.tx0 = e->x, W.ty0 = e->y, W.touch_t0 = W.t;
        if (W.mode == MODE_DARK) open_menu();
        break;
    case EV_TOUCH_MOVE:
        W.tx = e->x, W.ty = e->y;
        if (fabsf(e->x - W.tx0) + fabsf(e->y - W.ty0) > 6) W.touch_moved = true;
        break;
    case EV_TOUCH_UP: {
        bool was = W.touch, tap = W.touch && !W.touch_moved && W.t - W.touch_t0 < 0.25f;
        W.touch = false;
        /* a sideways swipe turns the help pages */
        float dx = W.tx - W.tx0, dy = W.ty - W.ty0;   /* to where the finger last was */
        if (was && W.mode == MODE_PAUSE && W.menu == MENU_HELP && fabsf(dx) > 25 && fabsf(dx) > fabsf(dy)) {
            help_step(dx < 0 ? 1 : -1);
            break;
        }
        if (!tap) break;
        if (W.mode == MODE_TITLE) start_play();
        else if (W.mode == MODE_PAUSE) menu_tap(e->x, e->y);
        else if (W.mode == MODE_PLAY && !W.in_car) enter_or_exit();
        break;
    }
    case EV_BOOT_DOWN:
        W.boot = true, W.boot_t0 = W.t;
        if (W.mode == MODE_DARK) open_menu();
        break;
    case EV_BOOT_UP: {
        bool tap = W.boot && W.t - W.boot_t0 < 0.25f;
        W.boot = false;
        if (!tap) break;
        if (W.mode == MODE_TITLE) start_play();
        else if (W.mode == MODE_PLAY) enter_or_exit();
        else if (W.mode == MODE_PAUSE) menu_boot();
        break;
    }
    case EV_PWR_TAP:   /* one press: the menu; again: back to the game */
        if (W.mode == MODE_PLAY || W.mode == MODE_TITLE || W.mode == MODE_DARK) open_menu();
        else if (W.mode == MODE_PAUSE) close_menu();
        break;
    case EV_PWR_HOLD:
        if (W.mode == MODE_PLAY) W.menu_from = MODE_PLAY;
        mp_stop();
        if (W.mode != MODE_TITLE) save();
        plat_hush();
        W.mode = MODE_DARK;
        plat_log("saved; power off");
        plat_power_off();
        break;
    case EV_SET:
        switch (e->a) {
        case SET_CASH: W.cash = e->b; break;
        case SET_MULT: W.mult = (uint8_t)(e->b < 1 ? 1 : e->b > 5 ? 5 : e->b); break;
        case SET_HEAT: W.heat = (uint8_t)(e->b < 0 ? 0 : e->b > 5 ? 5 : e->b); if (W.heat) heat_up(); break;
        case SET_JOB: {
            if (W.mode != MODE_PLAY) start_play();
            int b = city_nearest_place(PL_BEACON, player_x(), player_y());
            if (b >= 0) job_start(b, e->b);
            break;
        }
        case SET_STEER: W.steer_mode = (uint8_t)(e->b % 3); level_here(); break;
        case SET_SOUND: W.sound = (uint8_t)(e->b < 0 ? 0 : e->b > 2 ? 2 : e->b); plat_set_volume_mode(W.sound); break;
        case SET_CAR: {
            if (W.mode != MODE_PLAY) start_play();
            /* the nearest open road or pavement tile, clear of other cars */
            int ptx = (int)player_x() >> TSH, pty = (int)player_y() >> TSH;
            for (int r = 1; r < 6; r++)
                for (int k = 0; k < 8 * r; k++) {
                    int dx = k < 2 * r ? k - r : k < 4 * r ? r : k < 6 * r ? 5 * r - k : -r;
                    int dy = k < 2 * r ? -r : k < 4 * r ? k - 3 * r : k < 6 * r ? r : 7 * r - k;
                    int tx = ptx + dx, ty = pty + dy, t = city_tile(tx, ty);
                    if (!city_is_road(t) && t != T_WALK) continue;
                    float x = tx * TS + TS / 2, y = ty * TS + TS / 2;
                    bool clear = true;
                    for (int c = 0; c < MAX_CARS; c++)
                        if (W.cars[c].used && dist2(x, y, W.cars[c].x, W.cars[c].y) < 20 * 20) clear = false;
                    if (!clear) continue;
                    int f = city_info(tx, ty);
                    float a = (f & RI_LANE) ? ((f & RI_DIR) - 1) * (PI_F / 2) : 0;
                    int i = car_spawn(e->b % M_COUNT, rndi(CC_COUNT), R_PARKED, x, y, a, 0);
                    if (i >= 0) W.cars[i].driver = 0;
                    if (!W.in_car) W.px = x - cosf(a) * 0 + 12 * (dx < 0 ? 1 : dx > 0 ? -1 : 0), W.py = y + 12 * (dy < 0 ? 1 : dy > 0 ? -1 : 0);
                    r = 99;
                    break;
                }
            break;
        }
        case SET_WIPE:
            W.cash = 0, W.earned = 0, W.mult = 1, W.jobs_done = 0, W.won = 0;
            save();
            break;
        case SET_GOD: W.god = e->b != 0; break;
        }
        break;
    case EV_WARP: {
        if (W.mode != MODE_PLAY) start_play();
        float x = e->a * TS + TS / 2, y = e->b * TS + TS / 2;
        if (W.in_car) { W.cars[W.car].x = x, W.cars[W.car].y = y, W.cars[W.car].vx = W.cars[W.car].vy = 0; }
        else W.px = x, W.py = y;
        W.cx = x, W.cy = y;
        break;
    }
    case EV_MP:
        switch (e->a) {
        case MP_CMD_OFF: mp_stop(); break;
        case MP_CMD_HOST: mp_start(true); break;
        case MP_CMD_JOIN: mp_start(false); break;
        case MP_CMD_AUTO: mp_auto(); break;
        case MP_CMD_MODE: mp_select_mode(e->b); break;
        case MP_CMD_MEET: mp_meet_up(); break;
        case MP_CMD_HONK: mp_honk(); break;
        }
        break;
    }
}

/* ------------------------------------------------------------------ the loop */

static void step(float dt)
{
    W.t += dt;
    W.mode_t += dt;
    if (W.banner_t > 0) W.banner_t -= dt;
    if (W.big_t > 0) W.big_t -= dt;
    if (W.mode == MODE_PAUSE && W.menu_anim < 1) W.menu_anim = fminf(1, W.menu_anim + dt / 0.16f);
    switch (W.mode) {
    case MODE_TITLE: {
        cars_step(dt);
        if (W.attract < 0 || !W.cars[W.attract].used || W.cars[W.attract].role != R_TRAFFIC) pick_attract();
        if (W.attract >= 0) {
            const car_t *c = &W.cars[W.attract];
            camera_follow(c->x, c->y, c->vx, c->vy, 0.85f, dt);
        }
        break;
    }
    case MODE_PLAY:
        if (W.in_car) drive_step(dt);
        else foot_step(dt);
        cars_step(dt);
        flow_update();
        heat_update(dt);
        job_update(dt);
        paint_update(dt);
        drops_update(dt);
        camera_update(dt);
        W.save_t += dt;
        if (W.dirty && W.save_t > 60) save();
        break;
    case MODE_DOWN:
        cars_step(dt);
        camera_update(dt);
        if (W.mode_t > 3.2f) respawn();
        break;
    default:
        break;
    }
    if (W.mode != MODE_DARK) mp_tick(dt);
    /* sound state */
    float siren = 0;
    if (W.heat > 0 && W.mode == MODE_PLAY) {
        for (int i = 0; i < MAX_CARS; i++) {
            const car_t *c = &W.cars[i];
            if (!c->used || c->role != R_POLICE || c->ai != AI_CHASE || !c->driver) continue;
            float d = sqrtf(dist2(c->x, c->y, player_x(), player_y()));
            siren = fmaxf(siren, clampf(1 - d / 400, 0, 1));
        }
    }
    W.siren = siren;
    W.skid = W.in_car && W.mode == MODE_PLAY ? clampf((W.cars[W.car].skid - 25) / 60, 0, 1) : 0;
}

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    gfx_init();
    city_generate(CITY_SEED);
    load();
    cars_reset();
    mp_init();
    memset(&W.job, 0, sizeof(W.job));
    W.job.car = -1, W.job.beacon = -1;
    W.attract = -1;
    W.z = 0.85f;
    /* the title screen: a camera drifting with the traffic downtown */
    int b = city_place_of(PL_BANK, 0);
    W.cx = b >= 0 ? city_place[b].tx * TS : 64 * TS, W.cy = b >= 0 ? city_place[b].ty * TS : 64 * TS;
    W.px = W.cx, W.py = W.cy;
    W.mode = MODE_TITLE;
    randomize_outfit();
    for (int i = 0; i < 40; i++) cars_step(0.05f);   /* let some traffic appear */
    plat_log("city: %d buildings, %d places", city_nbld, city_nplace);
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)t;
    if (m && m->valid) {
        W.gx = m->gx, W.gy = m->gy, W.gz = m->gz;
        if (!W.tilt_valid) { W.tilt_valid = true; wheel_update(m, 0); level_here(); }
        wheel_update(m, dt > 0.1f ? 0.1f : dt);
    }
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
    if (W.mode == MODE_PAUSE) return W.menu_anim < 1 ? 16 : (W.menu == MENU_SET || W.menu == MENU_MP) ? 33 : 50;
    return 16;
}
uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 220; }

void game_sound(game_sound_t *s)
{
    s->engine = W.in_car && (W.mode == MODE_PLAY || W.mode == MODE_DOWN) && W.cars[W.car].hp > 0;
    if (s->engine) {
        const car_t *c = &W.cars[W.car];
        s->rpm = clampf(car_speed(c) / MODELS[c->model].vmax, 0, 1);
        s->load = fabsf(c->thr);
    } else {
        s->rpm = s->load = 0;
    }
    s->siren = W.siren;
    s->skid = W.skid;
    s->paused = W.mode == MODE_PAUSE || W.mode == MODE_DARK;
}

void game_status(char *buf, int n)
{
    static const char *const MODES[] = {"title", "play", "menu", "down", "dark"};
    static const char *const MENUS[] = {"main", "map", "help", "settings", "mp"};
    static const char *const STEER[] = {"touch", "tilt", "gyro"};
    int cops = 0, cars = 0, peds = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        if (!W.cars[i].used) continue;
        cars++;
        cops += W.cars[i].role == R_POLICE;
    }
    for (int i = 0; i < MAX_PEDS; i++) peds += W.peds[i].used;
    snprintf(buf, n, "mode=%s cash=%ld mult=%d heat=%d seen=%d job=%s stage=%d timer=%.0f incar=%d spd=%.0f "
             "x=%.0f y=%.0f tile=%d,%d cops=%d cars=%d peds=%d jobs=%d menu=%s page=%d steer=%s rescues=%d god=%d "
             "wheel=%.0f mp=%s mpmode=%s p2=%d",
             MODES[W.mode], (long)W.cash, W.mult, W.heat, W.seen, JOB_NAMES[W.job.type], W.job.stage, W.job.timer,
             W.in_car, player_speed(), player_x(), player_y(), (int)player_x() >> TSH, (int)player_y() >> TSH, cops,
             cars, peds, W.jobs_done, MENUS[W.menu < 5 ? W.menu : 0], W.help_page, STEER[W.steer_mode % 3], W.rescues,
             W.god, W.wheel * 57.2958f, mp_state_name(), mp_mode_name(W.mp.mode), W.mp.peer_valid ? 1 : 0);
}

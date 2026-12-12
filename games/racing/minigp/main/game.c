// Mini GP main game loop, menus, input routing, persistence, and audio state. Portable C.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "help.h"

#define STEP (1.0f / 60.0f)
#define QN   32

world_t W;

static game_ev_t s_q[QN];
static int s_qh, s_qt;
static float s_acc;

uint32_t wrand(void)
{
    W.rng = W.rng * 1664525u + 1013904223u;
    return W.rng;
}
float wrandf(void) { return (wrand() >> 8) * (1.0f / 16777216.0f); }
int wrandi(int n) { return n > 0 ? (int)((wrand() >> 8) % (uint32_t)n) : 0; }

/* ------------------------------------------------------------------ event queue */

void game_post(const game_ev_t *e)
{
    plat_lock();
    int next = (s_qt + 1) % QN;
    if (next != s_qh) {
        s_q[s_qt] = *e;
        s_qt = next;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool pop_ev(game_ev_t *e)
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

/* ------------------------------------------------------------------ HUD / audio / save */

void game_banner(const char *a, const char *b, float secs)
{
    snprintf(W.banner_a, sizeof(W.banner_a), "%.*s", (int)sizeof(W.banner_a) - 1, a ? a : "");
    snprintf(W.banner_b, sizeof(W.banner_b), "%.*s", (int)sizeof(W.banner_b) - 1, b ? b : "");
    W.banner_t = secs;
}

void game_big(const char *t, uint8_t col, float secs)
{
    snprintf(W.big, sizeof(W.big), "%.*s", (int)sizeof(W.big) - 1, t ? t : "");
    W.big_col = col;
    W.big_t = secs;
}

void game_say(const char *t)
{
    if (W.sound) plat_say(t);
    plat_log("say: %s", t);
}

void game_sfx(sfx_t s)
{
    if (W.sound) plat_sfx(s);
}

void game_save_now(void)
{
    W.save.ver = 2;
    W.save.my_kart = W.my_kart;
    W.save.course = W.course;
    W.save.steer = W.steer;
    W.save.sound = W.sound;
    W.save.npcs_on = W.npcs_on ? 1 : 0;
    plat_save(&W.save, sizeof(W.save));
}

static void load_save(void)
{
    save_rec_t r;
    memset(&r, 0, sizeof(r));
    if (plat_load(&r, sizeof(r)) == sizeof(r) && (r.ver == 1 || r.ver == 2)) {
        W.save = r;
        W.my_kart = r.my_kart % KART_COUNT;
        W.course = r.course % COURSE_COUNT;
        /* Migrate v1 saves to default GYRO steering */
        W.steer = (r.ver == 2) ? (r.steer % STEER_COUNT) : STEER_GYRO;
        W.sound = r.sound % 3;
        W.npcs_on = r.npcs_on != 0;
    } else {
        W.my_kart = KART_ZIPSTER;
        W.course = COURSE_SUNNY;
        W.steer = STEER_GYRO;
        W.sound = 2;
        W.npcs_on = true;
    }
    W.mp.npcs_on = W.npcs_on;
}

/* Gyro steering wheel: integrates turn rate wz; when held upright pulls toward gravity (zero drift),
 * when held flat eases gently back to neutral. Automatically flips sign if sensor reads inverted. */
static float s_gsign = 1.0f, s_gvote = 0.0f, s_acc_prev = 0.0f;

static void wheel_update(const game_motion_t *m, float dt)
{
    float inplane = sqrtf(m->gx * m->gx + m->gy * m->gy);
    float acc = atan2f(-m->gx, m->gy);
    if (dt > 0 && inplane > 0.4f && fabsf(m->wz) > 0.5f) {
        float dacc = angdiff(acc, s_acc_prev) / dt;
        if (fabsf(dacc) > 0.5f) s_gvote = clampf(s_gvote + (dacc * m->wz * s_gsign > 0 ? dt : -dt), -1.0f, 1.0f);
        if (s_gvote < -0.4f) {
            s_gsign = -s_gsign;
            s_gvote = 0.0f;
            plat_log("gyro: reads the other way round; flipped");
        }
    }
    s_acc_prev = acc;
    W.wz = m->wz * s_gsign;
    W.wheel_raw += W.wz * dt;
    if (inplane > 0.25f) {
        float w = clampf((inplane - 0.25f) / 0.35f, 0.0f, 1.0f);
        W.wheel_raw += angdiff(acc, W.wheel_raw) * w * fminf(1.0f, dt * 3.0f);
    } else {
        W.wheel_raw -= angdiff(W.wheel_raw, W.wheel0) * fminf(1.0f, dt * 0.15f);
    }
    W.wheel_raw = angdiff(W.wheel_raw, 0.0f);
    W.wheel = angdiff(W.wheel_raw, W.wheel0);
}

void game_level_gyro(void)
{
    W.gx0 = W.mot.gx;
    W.gy0 = W.mot.gy;
    W.wheel0 = W.wheel_raw;
    W.wheel = 0.0f;
}

/* ------------------------------------------------------------------ mode transitions */

void game_start_race(int course, bool cup, int cup_race, bool is_mp, uint32_t seed)
{
    course = ((course % COURSE_COUNT) + COURSE_COUNT) % COURSE_COUNT;
    W.course = (uint8_t)course;
    W.cup_mode = cup;
    W.cup_race = (uint8_t)(cup_race % COURSE_COUNT);
    if (!cup || cup_race == 0) memset(W.cup_pts, 0, sizeof(W.cup_pts));
    W.mode = MODE_RACE;
    W.mode_t = 0;
    W.banner_t = 0;
    game_level_gyro();
    race_setup(course, is_mp, seed);
    game_banner(COURSES[course].name, COURSES[course].terrain, 2.2f);
    game_say(COURSES[course].name);
}

void game_open_menu(int from)
{
    if (from == MODE_MENU || from == MODE_DARK) from = MODE_TITLE;
    W.menu_from = (uint8_t)from;
    W.mode = MODE_MENU;
    W.menu = MENU_MAIN;
    W.banner_t = 0;
    game_sfx(SFX_TAP);
}

void game_close_menu(void)
{
    W.mode = W.menu_from;
    if (W.mode == MODE_MENU || W.mode == MODE_DARK) W.mode = MODE_TITLE;
    game_sfx(SFX_TAP);
}

/* ------------------------------------------------------------------ UI tap handlers */

static void help_open(int page)
{
    W.menu = MENU_HELP;
    W.help_page = (uint8_t)(page % HELP_PAGES);
    plat_hush();
    game_say(HELP[W.help_page].say);
}

static void title_tap(float x, float y)
{
    if (fabsf(x - LC) > 56) return;
    if (y >= 64 && y <= 84) {
        /* SINGLE RACE -> Garage -> Course */
        W.cup_mode = false;
        W.menu_from = MODE_TITLE;
        W.mode = MODE_GARAGE;
        game_sfx(SFX_TAP);
    } else if (y > 84 && y <= 103) {
        /* GRAND PRIX CUP -> Garage -> Race 1 */
        W.cup_mode = true;
        W.cup_race = 0;
        W.course = COURSE_SUNNY;
        W.menu_from = MODE_TITLE;
        W.mode = MODE_GARAGE;
        game_sfx(SFX_TAP);
    } else if (y > 103 && y <= 124) {
        /* 2P BLUETOOTH */
        W.menu_from = MODE_TITLE;
        W.mode = MODE_MENU;
        W.menu = MENU_MP;
        game_sfx(SFX_TAP);
    }
}

static void garage_tap(float x, float y)
{
    if (y >= 118) {
        game_save_now();
        if (W.mp.linked) mp_notify_pick(W.my_kart, 0);
        if (W.menu_from == MODE_MENU) {
            W.mode = MODE_MENU;
            W.menu = MENU_MAIN;
        } else if (W.cup_mode) {
            W.course = COURSE_SUNNY;
            W.mode = MODE_COURSE;
        } else {
            W.mode = MODE_COURSE;
        }
        game_sfx(SFX_GO);
        return;
    }
    if (x < LC - 12) {
        W.my_kart = (uint8_t)((W.my_kart + KART_COUNT - 1) % KART_COUNT);
        game_sfx(SFX_TAP);
    } else if (x > LC + 12) {
        W.my_kart = (uint8_t)((W.my_kart + 1) % KART_COUNT);
        game_sfx(SFX_TAP);
    }
}

static void course_tap(float x, float y)
{
    if (y >= 108) {
        game_save_now();
        mp_launch_race(W.course, W.cup_mode, 0, W.mp.linked ? W.mp.npcs_on : W.npcs_on);
        return;
    }
    if (x < LC - 12) {
        W.course = (uint8_t)((W.course + COURSE_COUNT - 1) % COURSE_COUNT);
        game_sfx(SFX_TAP);
    } else if (x > LC + 12) {
        W.course = (uint8_t)((W.course + 1) % COURSE_COUNT);
        game_sfx(SFX_TAP);
    }
}

static void results_tap(float x, float y)
{
    (void)x;
    if (y >= 96 && y <= 118) {
        bool cup_next = W.cup_mode && (W.cup_race + 1 < COURSE_COUNT);
        int next_c = cup_next ? (W.cup_race + 1) : (W.cup_mode ? 0 : W.course);
        int next_r = cup_next ? (W.cup_race + 1) : 0;
        if (W.mp.linked && !W.mp.is_host) {
            mp_notify_pick(W.my_kart, cup_next ? 2 : 1);
            game_banner("ASKING HOST...", cup_next ? "NEXT TRACK" : "REMATCH!", 1.8f);
        } else {
            mp_launch_race(next_c, W.cup_mode, next_r, W.mp.linked ? W.mp.npcs_on : W.npcs_on);
        }
        game_sfx(SFX_TAP);
    } else if (y > 118) {
        W.mode = MODE_TITLE;
        game_sfx(SFX_TAP);
    }
}

static void menu_tap(float x, float y)
{
    switch (W.menu) {
    case MENU_MAIN: {
        int r = big_row(x, y, 5);
        if (r == 0) game_close_menu();
        else if (r == 1) { W.menu_from = MODE_MENU; W.mode = MODE_GARAGE; game_sfx(SFX_TAP); }
        else if (r == 2) { W.cup_mode = false; W.mode = MODE_COURSE; game_sfx(SFX_TAP); }
        else if (r == 3) { W.menu = MENU_MP; game_sfx(SFX_TAP); }
        else if (r == 4) { W.menu = MENU_SET; game_sfx(SFX_TAP); }
        break;
    }
    case MENU_MP: {
        int r = big_row(x, y, 5);
        if (W.mp.linked) {
            if (r == 0) mp_launch_race(W.course, false, 0, W.mp.npcs_on);
            else if (r == 1) mp_launch_race(COURSE_SUNNY, true, 0, W.mp.npcs_on);
            else if (r == 2) { W.course = (uint8_t)((W.course + 1) % COURSE_COUNT); game_sfx(SFX_TAP); }
            else if (r == 3) { W.mp.npcs_on = !W.mp.npcs_on; W.npcs_on = W.mp.npcs_on; game_sfx(SFX_TAP); }
            else if (r == 4) { mp_stop(); game_sfx(SFX_TAP); }
        } else {
            if (r == 0) { if (W.mp.state != PLAT_MP_AUTO) mp_auto(); game_sfx(SFX_TAP); }
            else if (r == 1) { if (W.mp.state != PLAT_MP_HOSTING) mp_start(true); game_sfx(SFX_TAP); }
            else if (r == 2) { if (W.mp.state != PLAT_MP_SCANNING && W.mp.state != PLAT_MP_CONNECTING) mp_start(false); game_sfx(SFX_TAP); }
            else if (r == 3) { mp_stop(); game_sfx(SFX_TAP); }
            else if (r == 4 || r < 0) { W.menu = MENU_MAIN; game_sfx(SFX_TAP); }
        }
        break;
    }
    case MENU_SET: {
        int r = big_row(x, y, 5);
        if (r == 0) { W.steer = (uint8_t)((W.steer + 1) % STEER_COUNT); game_level_gyro(); game_save_now(); game_sfx(SFX_TAP); }
        else if (r == 1) { W.sound = (uint8_t)((W.sound + 2) % 3); plat_set_volume_mode(W.sound); game_save_now(); game_sfx(SFX_TAP); }
        else if (r == 2) { W.npcs_on = !W.npcs_on; W.mp.npcs_on = W.npcs_on; game_save_now(); game_sfx(SFX_TAP); }
        else if (r == 3) { help_open(0); game_sfx(SFX_TAP); }
        else if (r == 4 && x < LC) { game_save_now(); game_sfx(SFX_TAP); plat_open_library(); }
        else { W.menu = MENU_MAIN; game_sfx(SFX_TAP); }
        break;
    }
    case MENU_HELP:
        if (W.help_page + 1 < HELP_PAGES) help_open(W.help_page + 1);
        else { W.menu = MENU_MAIN; plat_hush(); }
        game_sfx(SFX_TAP);
        break;
    }
}

static void handle_ev(const game_ev_t *e)
{
    switch (e->type) {
    case EV_TOUCH_DOWN:
        W.touch = true; W.touch_moved = false;
        W.tx = e->x; W.ty = e->y; W.tx0 = e->x; W.ty0 = e->y; W.touch_t0 = W.t;
        if (W.mode == MODE_DARK) {
            W.mode = MODE_TITLE;
            mp_auto();
            W.touch_moved = true;
        }
        break;
    case EV_TOUCH_MOVE:
        W.tx = e->x; W.ty = e->y;
        if (fabsf(e->x - W.tx0) + fabsf(e->y - W.ty0) > 7) W.touch_moved = true;
        break;
    case EV_TOUCH_UP: {
        bool tapped = W.touch && !W.touch_moved && (W.t - W.touch_t0 < 0.35f);
        W.touch = false;
        if (!tapped) break;
        if (W.mode == MODE_TITLE) title_tap(e->x, e->y);
        else if (W.mode == MODE_GARAGE) garage_tap(e->x, e->y);
        else if (W.mode == MODE_COURSE) course_tap(e->x, e->y);
        else if (W.mode == MODE_RESULTS) results_tap(e->x, e->y);
        else if (W.mode == MODE_MENU) menu_tap(e->x, e->y);
        else if (W.mode == MODE_RACE && (W.steer == STEER_GYRO || (e->y >= 16 && e->y <= 34 && fabsf(e->x - LC) <= 34))) {
            /* In GYRO mode any quick tap fires your item; in TILT/TOUCH tapping the Item Box fires it */
            race_use_item(0);
        }
        break;
    }
    case EV_BOOT_DOWN:
        W.boot = true; W.boot_t0 = W.t; W.boot_long = false;
        if (W.mode == MODE_DARK) { W.mode = MODE_TITLE; mp_auto(); W.boot_long = true; }
        break;
    case EV_BOOT_UP: {
        bool tapped = W.boot && !W.boot_long && (W.t - W.boot_t0 < 0.38f);
        W.boot = false;
        if (!tapped) break;
        if (W.mode == MODE_RACE) race_use_item(0);
        else if (W.mode == MODE_TITLE) { W.cup_mode = false; W.mode = MODE_GARAGE; game_sfx(SFX_TAP); }
        else if (W.mode == MODE_GARAGE) garage_tap(LC, 130);
        else if (W.mode == MODE_COURSE) course_tap(LC, 120);
        else if (W.mode == MODE_RESULTS) results_tap(LC, 108);
        else if (W.mode == MODE_MENU) {
            if (W.menu == MENU_MAIN) help_open(0);
            else if (W.menu == MENU_HELP) menu_tap(LC, LC);
            else W.menu = MENU_MAIN;
            game_sfx(SFX_TAP);
        }
        break;
    }
    case EV_PWR_TAP:
        if (W.mode == MODE_DARK) { W.mode = MODE_TITLE; mp_auto(); }
        else if (W.mode == MODE_MENU) {
            if (W.menu != MENU_MAIN) { W.menu = MENU_MAIN; game_sfx(SFX_TAP); }
            else game_close_menu();
        } else {
            game_open_menu(W.mode);
        }
        break;
    case EV_PWR_HOLD:
        if (W.mode != MODE_TITLE) game_save_now();
        mp_stop();
        plat_hush();
        plat_open_library();
        W.mode = MODE_DARK;
        break;
    case EV_SET:
        switch (e->a) {
        case SET_KART:   W.my_kart = (uint8_t)clampi(e->b, 0, KART_COUNT - 1); break;
        case SET_COURSE: W.course = (uint8_t)clampi(e->b, 0, COURSE_COUNT - 1); break;
        case SET_ITEM:   if (W.mode == MODE_RACE) W.karts[0].item = (uint8_t)clampi(e->b, 0, ITEM_COUNT - 1); break;
        case SET_STEER:  W.steer = (uint8_t)clampi(e->b, 0, STEER_COUNT - 1); break;
        case SET_SOUND:  W.sound = (uint8_t)clampi(e->b, 0, 2); plat_set_volume_mode(W.sound); break;
        case SET_NPCS:   W.npcs_on = e->b != 0; W.mp.npcs_on = W.npcs_on; break;
        case SET_AUTO:   W.auto_drive = e->b != 0; break;
        case SET_LAP:
            if (W.mode == MODE_RACE) {
                W.karts[0].lap = (uint8_t)clampi(e->b, 1, RACE_LAPS);
                W.karts[0].cp_mask = 7;
            }
            break;
        }
        break;
    case EV_MP:
        switch (e->a) {
        case MP_CMD_OFF:   mp_stop(); break;
        case MP_CMD_HOST:  mp_start(true); break;
        case MP_CMD_JOIN:  mp_start(false); break;
        case MP_CMD_AUTO:  mp_auto(); break;
        case MP_CMD_START: mp_launch_race(e->b >= 0 ? e->b : W.course, false, 0, W.mp.npcs_on); break;
        case MP_CMD_CUP:   mp_launch_race(COURSE_SUNNY, true, 0, W.mp.npcs_on); break;
        case MP_CMD_NPCS:  W.mp.npcs_on = e->b != 0; W.npcs_on = W.mp.npcs_on; break;
        }
        break;
    }
}

/* ------------------------------------------------------------------ public loop */

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    gfx_init();
    W.rng = plat_rand() | 1u;
    load_save();
    plat_set_volume_mode(W.sound);
    W.mode = MODE_TITLE;
    mp_init();
    plat_log("minigp ready: kart=%s course=%s", KARTS[W.my_kart].name, COURSES[W.course].name);
}

static void step(float dt)
{
    W.t += dt;
    W.mode_t += dt;
    if (W.banner_t > 0) W.banner_t = fmaxf(0, W.banner_t - dt);
    if (W.big_t > 0) W.big_t = fmaxf(0, W.big_t - dt);
    if (W.mode == MODE_RACE) race_step(dt);
    if (W.mode != MODE_DARK) mp_tick(dt);
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)t;
    if (m) {
        W.mot = *m;
        if (m->valid) {
            if (!W.tilt_valid) { W.tilt_valid = true; wheel_update(m, 0.0f); game_level_gyro(); }
            wheel_update(m, dt > 0.1f ? 0.1f : dt);
        }
    }
    game_ev_t e;
    while (pop_ev(&e)) handle_ev(&e);
    if (dt > 0.1f) dt = 0.1f;
    s_acc += dt;
    int n = 0;
    while (s_acc >= STEP && n < 5) {
        step(STEP);
        s_acc -= STEP;
        n++;
    }
    if (n == 5) s_acc = 0;
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }

int game_frame_ms(void)
{
    if (W.mode == MODE_DARK) return 50;
    if (W.mode == MODE_RACE) return 16;
    if (W.mode == MODE_TITLE || W.mode == MODE_GARAGE) return 20;
    return 33;
}

uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 220; }

void game_sound(game_sound_t *s)
{
    memset(s, 0, sizeof(*s));
    s->paused = (W.mode == MODE_DARK);
    if (W.mode == MODE_RACE && W.rphase != RPH_COUNTDOWN) {
        const kart_t *k = &W.karts[0];
        float spd = sqrtf(k->vx * k->vx + k->vy * k->vy);
        s->engine = true;
        s->rpm = clampf(spd / 170.0f, 0.12f, 1.0f);
        s->boost = k->boost_t > 0 ? 1.0f : 0.0f;
        s->skid = (k->drift_dir != 0 || k->spin_t > 0) ? 0.8f : 0.0f;
        s->star = k->star_t > 0;
    } else if (W.mode == MODE_RACE && W.rphase == RPH_COUNTDOWN) {
        s->engine = true;
        s->rpm = (W.boot || W.touch) ? 0.55f : 0.18f;
    }
}

void game_status(char *buf, int n)
{
    static const char *const MODES[] = {"title", "garage", "course", "race", "results", "menu", "dark"};
    static const char *const MENUS[] = {"main", "mp", "set", "help"};
    static const char *const STEERS[] = {"gyro", "tilt", "touch"};
    const kart_t *me = &W.karts[0];
    float spd = sqrtf(me->vx * me->vx + me->vy * me->vy);
    snprintf(buf, (size_t)n,
             "mode=%s menu=%s kart=%s course=%s cup=%d rph=%d t=%.1f lap=%d/%d rank=%d/%d spd=%.0f "
             "wp=%d item=%s steer=%s wheel=%.0f drift=%.2f boost=%.2f star=%.2f mp=%s p2=%d wins=%u,%u",
             MODES[W.mode % 7], MENUS[W.menu % 4], KARTS[W.my_kart].name, COURSES[W.course].name,
             W.cup_mode ? 1 : 0, W.rphase, W.race_t, me->lap, RACE_LAPS, me->rank, W.nkarts, spd,
             me->wp, ITEM_NAMES[me->item], STEERS[W.steer % STEER_COUNT], W.wheel * 57.2958f,
             me->drift_t, me->boost_t, me->star_t,
             mp_state_name(), W.mp.peer_valid ? 1 : 0, (unsigned)W.mp.my_wins, (unsigned)W.mp.peer_wins);
}

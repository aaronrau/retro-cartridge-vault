// GigaWatt state machine, menus, 3-hero selector, inputs, persistence & BGM selector.
#include "game_int.h"

#include <stdio.h>
#include "help.h"

#define SAVE_VER 3
#define EVQ_N    48

const char *const HERO_NAMES[HERO_COUNT] = {"TRUMP", "VANCE", "ELON", "JENSEN"};
const char *const HERO_TAGS[HERO_COUNT]  = {"PRESIDENT", "VICE PREZ", "MARS FOUNDER", "CHIP LORD"};
const char *const OUTFIT_NAMES[HERO_COUNT][OUTFIT_COUNT] = {
    [HERO_TRUMP]  = {"NAVY SUIT", "CYBER-BOT", "GOLD VIP"},
    [HERO_VANCE]  = {"VP SUIT",   "CYBER-BOT", "TECH VEST"},
    [HERO_ELON]   = {"X-FLIGHT",  "CYBER-BOT", "MARS SUIT"},
    [HERO_JENSEN] = {"LEATHER",   "CYBER-BOT", "CHIP LORD"},
};

world_t W;

static game_ev_t s_evq[EVQ_N];
static volatile int s_ev_h, s_ev_t;

uint32_t wrand(void)
{
    uint32_t x = W.rng ? W.rng : 0xA51F3C9Du;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    W.rng = x;
    return x;
}

float wrandf(void) { return (float)(wrand() & 0xFFFFu) / 65536.0f; }
int wrandi(int n) { return n > 0 ? (int)(wrand() % (uint32_t)n) : 0; }

void game_banner(const char *a, const char *b, float secs)
{
    snprintf(W.banner_a, sizeof(W.banner_a), "%s", a ? a : "");
    snprintf(W.banner_b, sizeof(W.banner_b), "%s", b ? b : "");
    W.banner_t = secs;
}

void game_sfx(sfx_t s)
{
    if (W.sound > 0) plat_sfx(s);
}

void game_save_now(void)
{
    W.save.ver = SAVE_VER;
    W.save.ctrl = W.ctrl;
    W.save.sound = W.sound;
    W.save.my_hero = W.my_hero;
    W.save.my_outfit = W.my_outfit;
    W.save.jensen_unlocked = W.jensen_unlocked ? 1 : 0;
    W.save.mp_mode = W.mp_mode;
    W.save.mp_wins = W.mp.my_wins;
    plat_save(&W.save, sizeof(W.save));
}

void game_unlock_jensen(const char *reason)
{
    (void)reason;
    W.jensen_unlocked = true;
    W.save.jensen_unlocked = 1;
}

static void save_load_or_init(void)
{
    memset(&W.save, 0, sizeof(W.save));
    size_t n = plat_load(&W.save, sizeof(W.save));
    if (n >= sizeof(W.save) && W.save.ver == SAVE_VER) {
        W.ctrl = W.save.ctrl < CTRL_COUNT ? W.save.ctrl : CTRL_TOUCH;
        W.sound = W.save.sound <= 2 ? W.save.sound : 2;
        W.jensen_unlocked = true;
        W.my_hero = W.save.my_hero < HERO_COUNT ? W.save.my_hero : HERO_TRUMP;
        W.my_outfit = W.save.my_outfit < OUTFIT_COUNT ? W.save.my_outfit : OUTFIT_CLASSIC;
        W.mp_mode = W.save.mp_mode < MPMODE_COUNT ? W.save.mp_mode : MPMODE_COOP;
        W.mp.my_wins = W.save.mp_wins;
        if (W.save.unlocked < 1) W.save.unlocked = 1;
        if (W.save.unlocked > 4) W.save.unlocked = 4;
    } else {
        W.save.ver = SAVE_VER;
        W.save.unlocked = 4;
        W.ctrl = CTRL_TOUCH;
        W.sound = 2;
        W.my_hero = HERO_TRUMP;
        W.my_outfit = OUTFIT_CLASSIC;
        W.jensen_unlocked = true;
        W.mp_mode = MPMODE_COOP;
    }
    plat_set_volume_mode(W.sound);
}

static void set_mode(uint8_t m)
{
    W.mode = m;
    W.mode_t = 0;
}

void game_open_menu(int from)
{
    W.menu_from = (uint8_t)from;
    W.menu = MENU_MAIN;
    set_mode(MODE_MENU);
}

void game_close_menu(void)
{
    set_mode(W.menu_from);
}

void game_start_stage(int stage, int mp_mode, bool is_mp, uint32_t seed)
{
    static const char *const GAGS[STAGE_COUNT] = {
        "NO STEERING WHEEL!",
        "AC SET TO -99F!",
        "HORMUZ OIL $199!",
        "SAVE ALICE NOW!",
        "GRAB 5 AI GPUS!",
    };
    if (stage < 0 || stage >= STAGE_COUNT) stage = 0;
    W.stage = (uint8_t)stage;
    W.mp_mode = (uint8_t)clampi(mp_mode, 0, MPMODE_COUNT - 1);
    W.has_played = true;
    play_setup(stage, W.mp_mode, is_mp, seed);
    set_mode(MODE_PLAY);
    game_banner(STAGES[stage].name, GAGS[stage], 2.1f);
    plat_log("start %s (%s) mp=%d mode=%s hero=%s",
             STAGES[stage].code, STAGES[stage].name, is_mp ? 1 : 0,
             MPMODE_NAMES[W.mp_mode], HERO_NAMES[W.my_hero]);
}

int big_row(float x, float y, int n)
{
    if (x < 20 || x > LW - 20) return -1;
    for (int i = 0; i < n; i++) {
        float y0 = BIG_Y0 + i * BIG_DY;
        if (y >= y0 && y < y0 + 16) return i;
    }
    return -1;
}

static bool hit_rect(float x, float y, float rx, float ry, float rw, float rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* ------------------------------------------------------------------ UI Tap Handlers */

static void cycle_hero(void)
{
    /* Cycle freely through all 4 playable heroes: TRUMP -> VANCE -> ELON -> JENSEN! */
    W.my_hero = (uint8_t)((W.my_hero + 1) % HERO_COUNT);
    W.p[0].hero_id = W.my_hero;
    game_sfx(SFX_WATT);
    if (W.mp.linked) mp_notify_pick(W.my_hero, 0, W.mp_mode);
    game_banner(HERO_NAMES[W.my_hero], OUTFIT_NAMES[W.my_hero][W.my_outfit], 1.3f);
}

static void tap_title(float x, float y)
{
    if (hit_rect(x, y, 22, 82, 54, 19)) {
        /* 1P PLAY */
        game_sfx(SFX_TAP);
        set_mode(MODE_STAGES);
    } else if (hit_rect(x, y, 79, 82, 54, 19)) {
        /* 2P BLE */
        game_sfx(SFX_TAP);
        W.menu_from = MODE_TITLE;
        W.menu = MENU_MP;
        set_mode(MODE_MENU);
    } else if (hit_rect(x, y, 24, 105, 62, 16)) {
        /* Cycle Hero: TRUMP <-> ELON (+ Secret 3P JENSEN once unlocked!) */
        cycle_hero();
    } else if (hit_rect(x, y, 90, 105, 42, 16)) {
        /* MENU */
        game_sfx(SFX_TAP);
        game_open_menu(MODE_TITLE);
    } else if (y >= 46 && y < 80) {
        /* Tap diorama heroes -> swap distinct outfits LIVE! */
        W.my_outfit = (uint8_t)((W.my_outfit + 1) % OUTFIT_COUNT);
        W.p[0].outfit = W.my_outfit;
        game_sfx(SFX_LETTER);
        game_banner(HERO_NAMES[W.my_hero], OUTFIT_NAMES[W.my_hero][W.my_outfit], 1.3f);
    } else if (y < 46) {
        /* Quick tap top logo -> jump straight into 1-1 */
        game_sfx(SFX_TAP);
        game_start_stage(W.stage < STAGE_ARENA ? W.stage : STAGE_YARD, MPMODE_COOP, false, wrand());
    }
}

static void tap_stages(float x, float y)
{
    if (y >= 122) {
        game_sfx(SFX_TAP);
        set_mode(MODE_TITLE);
        return;
    }
    int r = big_row(x, y, 4);
    if (r >= 0 && r < 4) {
        game_sfx(SFX_TAP);
        W.stage = (uint8_t)r;
        if (W.mp.linked) {
            if (W.mp.is_host) mp_launch_stage(r, W.mp_mode);
            else {
                mp_notify_pick(W.my_hero, 1, W.mp_mode);
                game_banner("ASKED HOST", "STARTING...", 1.5f);
            }
        } else {
            game_start_stage(r, MPMODE_COOP, false, wrand());
        }
    }
}

static void tap_results(float x, float y)
{
    if (W.mode_t < 0.45f) return;
    if (hit_rect(x, y, 22, 102, 54, 18)) {
        /* NEXT / REMATCH */
        game_sfx(SFX_TAP);
        int next = W.stage;
        if (W.pphase == PLAY_CLEAR && W.stage < STAGE_CLUSTER && !(W.is_mp_run && W.mp_mode == MPMODE_VS)) {
            next = W.stage + 1;
        }
        if (W.is_mp_run && W.mp.linked) {
            if (W.mp.is_host) mp_launch_stage(next, W.mp_mode);
            else {
                mp_notify_pick(W.my_hero, 2, W.mp_mode);
                game_banner("REMATCH", "ASKING HOST", 1.5f);
            }
        } else {
            game_start_stage(next, MPMODE_COOP, false, wrand());
        }
    } else if (hit_rect(x, y, 79, 102, 54, 18)) {
        /* TITLE */
        game_sfx(SFX_TAP);
        set_mode(MODE_TITLE);
    }
}

static void tap_menu_main(float x, float y)
{
    if (y >= 122) {
        game_sfx(SFX_TAP);
        game_close_menu();
        return;
    }
    int r = big_row(x, y, 4);
    if (r == 0) {
        game_sfx(SFX_TAP);
        if (W.menu_from == MODE_PLAY) game_close_menu();
        else set_mode(MODE_STAGES);
    } else if (r == 1) {
        game_sfx(SFX_TAP);
        W.menu = MENU_MP;
    } else if (r == 2) {
        game_sfx(SFX_TAP);
        W.menu = MENU_SET;
    } else if (r == 3) {
        game_sfx(SFX_TAP);
        W.menu = MENU_HELP;
        W.help_page = 0;
    }
}

static void tap_menu_mp(float x, float y)
{
    if (y >= 122) {
        game_sfx(SFX_TAP);
        if (W.menu_from == MODE_TITLE) set_mode(MODE_TITLE);
        else W.menu = MENU_MAIN;
        return;
    }
    int r = big_row(x, y, 4);
    if (W.mp.linked) {
        if (r == 0) {
            /* START 2P! */
            game_sfx(SFX_TAP);
            int st = (W.mp_mode == MPMODE_VS) ? STAGE_ARENA : (W.stage < STAGE_ARENA ? W.stage : STAGE_YARD);
            if (W.mp.is_host) mp_launch_stage(st, W.mp_mode);
            else {
                mp_notify_pick(W.my_hero, 1, W.mp_mode);
                game_banner("READY!", "HOST START", 1.5f);
            }
        } else if (r == 1) {
            /* Cycle 2P Mode: CO-OP / RACE / VS CLASH */
            W.mp_mode = (uint8_t)((W.mp_mode + 1) % MPMODE_COUNT);
            game_sfx(SFX_TAP);
            mp_notify_pick(W.my_hero, 0, W.mp_mode);
        } else if (r == 2) {
            /* Cycle Stage or Hero */
            if (W.mp_mode == MPMODE_VS) {
                cycle_hero();
            } else {
                W.stage = (uint8_t)((W.stage + 1) % 4);
                game_sfx(SFX_TAP);
            }
        } else if (r == 3) {
            /* Disconnect */
            game_sfx(SFX_TAP);
            mp_stop();
        }
    } else {
        if (r == 0) {
            game_sfx(SFX_TAP);
            mp_auto();
            game_banner("BLE AUTO", "SEEKING 2P", 1.6f);
        } else if (r == 1) {
            game_sfx(SFX_TAP);
            mp_start(true);
            game_banner("BLE HOST", "WAITING...", 1.6f);
        } else if (r == 2) {
            game_sfx(SFX_TAP);
            mp_start(false);
            game_banner("BLE JOIN", "SCANNING...", 1.6f);
        } else if (r == 3) {
            game_sfx(SFX_TAP);
            W.mp_mode = (uint8_t)((W.mp_mode + 1) % MPMODE_COUNT);
        }
    }
}

static void tap_menu_set(float x, float y)
{
    if (y >= 122) {
        game_sfx(SFX_TAP);
        game_save_now();
        W.menu = MENU_MAIN;
        return;
    }
    int r = big_row(x, y, 4);
    if (r == 0) {
        W.ctrl = (uint8_t)((W.ctrl + 1) % CTRL_COUNT);
        game_sfx(SFX_TAP);
    } else if (r == 1) {
        W.sound = (uint8_t)((W.sound + 1) % 3);
        plat_set_volume_mode(W.sound);
        game_sfx(SFX_TAP);
    } else if (r == 2) {
        W.my_outfit = (uint8_t)((W.my_outfit + 1) % OUTFIT_COUNT);
        W.p[0].outfit = W.my_outfit;
        game_sfx(SFX_WATT);
    } else if (r == 3) {
        game_sfx(SFX_TAP);
        if (W.has_played) game_save_now();
        plat_open_library();
    }
}

static void tap_menu_help(float x, float y)
{
    if (y >= 122) {
        game_sfx(SFX_TAP);
        W.menu = MENU_MAIN;
        return;
    }
    game_sfx(SFX_TAP);
    if (x < LC) W.help_page = (uint8_t)((W.help_page + HELP_PAGES - 1) % HELP_PAGES);
    else W.help_page = (uint8_t)((W.help_page + 1) % HELP_PAGES);
}

/* ------------------------------------------------------------------ Event Handling */

static void apply_set(int field, int val)
{
    switch (field) {
    case SET_STAGE:
        W.stage = (uint8_t)clampi(val, 0, STAGE_COUNT - 1);
        game_start_stage(W.stage, W.stage == STAGE_ARENA ? MPMODE_VS : W.mp_mode, W.mp.linked, wrand());
        break;
    case SET_CTRL:
        W.ctrl = (uint8_t)clampi(val, 0, CTRL_COUNT - 1);
        break;
    case SET_SOUND:
        W.sound = (uint8_t)clampi(val, 0, 2);
        plat_set_volume_mode(W.sound);
        break;
    case SET_HERO:
        W.my_hero = (uint8_t)clampi(val, 0, HERO_COUNT - 1);
        if (W.my_hero == HERO_JENSEN) W.jensen_unlocked = true;
        W.p[0].hero_id = W.my_hero;
        break;
    case SET_OUTFIT:
        W.my_outfit = (uint8_t)clampi(val, 0, OUTFIT_COUNT - 1);
        W.p[0].outfit = W.my_outfit;
        break;
    case SET_SECRET:
        if (val != 0) game_unlock_jensen("CMD");
        else {
            W.jensen_unlocked = false;
            if (W.my_hero == HERO_JENSEN) W.my_hero = HERO_TRUMP;
        }
        break;
    case SET_POWER:
        W.p[0].power = (uint8_t)clampi(val, POW_BASE, POW_CRYO);
        break;
    case SET_MPMODE:
        W.mp_mode = (uint8_t)clampi(val, 0, MPMODE_COUNT - 1);
        break;
    case SET_GOD:
        W.god_mode = val != 0;
        break;
    case SET_POSX: {
        int tx = clampi(val, 1, W.lvl_w - 2);
        W.p[0].x = (tx + 0.5f) * TILE_SZ;
        /* Scan upward so teleport never lands inside solid blocks */
        int sy_tile = 11;
        while (sy_tile > 2 && level_is_solid(level_get(tx, sy_tile))) sy_tile--;
        W.p[0].y = (sy_tile + 1.0f) * TILE_SZ;
        W.p[0].vx = W.p[0].vy = 0;
        W.p[0].climbing = false;
        W.cam_x = clampf(W.p[0].x - 56.0f, 0.0f, (float)(W.lvl_w * TILE_SZ - LW));
        break;
    }
    case SET_POSY:
        W.p[0].y = clampf((float)val * TILE_SZ, 20.0f, 128.0f);
        W.p[0].vy = 0;
        break;
    default:
        break;
    }
}

static void apply_mp_cmd(int cmd, int arg)
{
    switch (cmd) {
    case MP_CMD_OFF:   mp_stop(); break;
    case MP_CMD_HOST:  mp_start(true); break;
    case MP_CMD_JOIN:  mp_start(false); break;
    case MP_CMD_AUTO:  mp_auto(); break;
    case MP_CMD_MODE:  W.mp_mode = (uint8_t)clampi(arg, 0, MPMODE_COUNT - 1); break;
    case MP_CMD_START: {
        int st = (arg >= 0 && arg < STAGE_COUNT) ? arg :
                 (W.mp_mode == MPMODE_VS ? STAGE_ARENA : W.stage);
        if (W.mp.linked && W.mp.is_host) mp_launch_stage(st, W.mp_mode);
        else if (W.mp.linked) mp_notify_pick(W.my_hero, 1, W.mp_mode);
        else game_start_stage(st, W.mp_mode, false, wrand());
        break;
    }
    default: break;
    }
}

static void handle_ev(const game_ev_t *e)
{
    if (W.mode == MODE_DARK && e->type != EV_SET && e->type != EV_MP) {
        if (e->type == EV_PWR_TAP || e->type == EV_TOUCH_DOWN || e->type == EV_BOOT_DOWN) {
            set_mode(MODE_TITLE);
            return;
        }
    }

    switch (e->type) {
    case EV_TOUCH_DOWN:
        W.touch = true;
        W.touch_moved = false;
        W.tx = W.tx0 = e->x;
        W.ty = W.ty0 = e->y;
        W.touch_t0 = W.t;
        if (W.mode == MODE_PLAY && W.pphase == PLAY_ACTIVE) {
            /* Top-center CRYO! pill when Cryo Blaster active */
            if (W.p[0].power == POW_CRYO && hit_rect(e->x, e->y, 50, 30, 55, 16)) {
                W.cryo_req = true;
            }
        }
        break;

    case EV_TOUCH_MOVE:
        if (fabsf(e->x - W.tx0) + fabsf(e->y - W.ty0) > 6.0f) W.touch_moved = true;
        W.tx = e->x;
        W.ty = e->y;
        break;

    case EV_TOUCH_UP: {
        bool tap = !W.touch_moved || (W.t - W.touch_t0 < 0.35f);
        W.touch = false;
        if (W.mode == MODE_TITLE && tap) tap_title(e->x, e->y);
        else if (W.mode == MODE_STAGES && tap) tap_stages(e->x, e->y);
        else if (W.mode == MODE_RESULTS && tap) tap_results(e->x, e->y);
        else if (W.mode == MODE_MENU && tap) {
            if (W.menu == MENU_MAIN) tap_menu_main(e->x, e->y);
            else if (W.menu == MENU_MP) tap_menu_mp(e->x, e->y);
            else if (W.menu == MENU_SET) tap_menu_set(e->x, e->y);
            else if (W.menu == MENU_HELP) tap_menu_help(e->x, e->y);
        }
        break;
    }

    case EV_BOOT_DOWN:
        W.boot = true;
        W.boot_t0 = W.t;
        W.boot_long = false;
        if (W.mode == MODE_TITLE) {
            game_sfx(SFX_TAP);
            game_start_stage(W.stage < STAGE_ARENA ? W.stage : STAGE_YARD, MPMODE_COOP, false, wrand());
        } else if (W.mode == MODE_STAGES) {
            game_sfx(SFX_TAP);
            game_start_stage(W.stage < STAGE_ARENA ? W.stage : STAGE_YARD, MPMODE_COOP, false, wrand());
        } else if (W.mode == MODE_RESULTS && W.mode_t > 0.45f) {
            tap_results(45, 110);
        } else if (W.mode == MODE_PLAY && W.pphase == PLAY_ACTIVE) {
            /* Mid-air BOOT tap while Cryo-Blaster active fires a Cryo Orb! */
            if (!W.p[0].grounded && !W.p[0].climbing && W.p[0].power == POW_CRYO) {
                W.cryo_req = true;
            }
        }
        break;

    case EV_BOOT_UP:
        W.boot = false;
        break;

    case EV_PWR_TAP:
        game_sfx(SFX_TAP);
        if (W.mode == MODE_PLAY) game_open_menu(MODE_PLAY);
        else if (W.mode == MODE_MENU) game_close_menu();
        else if (W.mode == MODE_STAGES) set_mode(MODE_TITLE);
        else if (W.mode == MODE_RESULTS) set_mode(MODE_TITLE);
        else if (W.mode == MODE_TITLE) game_open_menu(MODE_TITLE);
        break;

    case EV_PWR_HOLD:
        if (W.has_played) game_save_now();
        mp_stop();
        W.mode = MODE_DARK;
        plat_power_off();
        break;

    case EV_SET:
        apply_set(e->a, e->b);
        break;

    case EV_MP:
        apply_mp_cmd(e->a, e->b);
        break;

    default:
        break;
    }
}

/* ------------------------------------------------------------------ Public Game Loop */

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    W.rng = plat_rand() ^ 0x61676947u;
    save_load_or_init();
    mp_init();
    set_mode(MODE_TITLE);
    plat_log("GigaWatt ready (hero=%s ctrl=%d sound=%d)", HERO_NAMES[W.my_hero], W.ctrl, W.sound);
}

void game_post(const game_ev_t *e)
{
    plat_lock();
    int next = (s_ev_t + 1) % EVQ_N;
    if (next != s_ev_h) {
        s_evq[s_ev_t] = *e;
        s_ev_t = next;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static void update_play_inputs(void)
{
    W.move_in = 0.0f;
    W.climb_up = false;
    W.climb_dn = false;
    bool j = W.boot;

    if (W.ctrl == CTRL_TOUCH) {
        if (W.touch) {
            bool on_cryo_pill = (W.p[0].power == POW_CRYO && hit_rect(W.tx, W.ty, 50, 30, 55, 16));
            if (!on_cryo_pill) {
                /* Upper zone (y < 84) or center UP column (x=54..101, y=84..122): jump / climb UP */
                if (W.ty < 84.0f) {
                    j = true;
                    W.climb_up = true;
                } else if (W.tx >= 54.0f && W.tx <= 101.0f) {
                    if (W.ty >= 122.0f) {
                        W.climb_dn = true;   /* Lower-center: climb DOWN ladders! */
                    } else {
                        j = true;
                        W.climb_up = true;
                    }
                }
                /* Horizontal steering works smoothly across both lower and upper zones */
                if (W.tx < 56.0f) {
                    W.move_in = -1.0f;
                } else if (W.tx > 99.0f) {
                    W.move_in = 1.0f;
                }
            }
        }
    } else if (W.ctrl == CTRL_TILT) {
        if (W.mot.valid) {
            if (!W.tilt_valid) { W.gx0 = W.mot.gx; W.tilt_valid = true; }
            float dx = W.mot.gx - W.gx0;
            if (fabsf(dx) > 0.08f) W.move_in = clampf(dx * 3.8f, -1.0f, 1.0f);
        }
        if (W.touch) {
            bool on_cryo_pill = (W.p[0].power == POW_CRYO && hit_rect(W.tx, W.ty, 50, 30, 55, 16));
            if (!on_cryo_pill) {
                if (W.ty > 116.0f) W.climb_dn = true;
                else { j = true; W.climb_up = true; }
            }
        }
    } else {
        /* CTRL_AUTORUN */
        W.move_in = 0.92f;
        if (W.touch) {
            if (W.tx < 36.0f) W.move_in = -0.85f;
            else { j = true; W.climb_up = true; }
        }
    }

    W.jump_prev = W.jump_held;
    W.jump_held = j;
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    W.t = t;
    W.mode_t += dt;
    if (m) W.mot = *m;
    if (W.banner_t > 0.0f) {
        W.banner_t -= dt;
        if (W.banner_t < 0.0f) W.banner_t = 0.0f;
    }

    /* Drain input queue */
    while (true) {
        game_ev_t e;
        bool has = false;
        plat_lock();
        if (s_ev_h != s_ev_t) {
            e = s_evq[s_ev_h];
            s_ev_h = (s_ev_h + 1) % EVQ_N;
            has = true;
        }
        plat_unlock();
        if (!has) break;
        handle_ev(&e);
    }

    mp_tick(dt);

    if (W.mode == MODE_PLAY) {
        update_play_inputs();
        play_step(dt);
    }
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }
int game_frame_ms(void) { return W.mode == MODE_DARK ? 100 : 16; }
uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 210; }

void game_sound(game_sound_t *s)
{
    memset(s, 0, sizeof(*s));
    if (W.sound < 2 || W.mode == MODE_DARK) {
        s->bgm = BGM_NONE;
        s->paused = true;
        return;
    }
    if (W.mode == MODE_TITLE || W.mode == MODE_STAGES) {
        s->bgm = BGM_RALLY;
    } else if (W.mode == MODE_MENU) {
        s->bgm = BGM_RALLY;
        s->paused = true;
    } else if (W.mode == MODE_RESULTS) {
        s->bgm = (W.pphase == PLAY_CLEAR || W.winner == 1) ? BGM_VICTORY : BGM_NONE;
    } else if (W.mode == MODE_PLAY) {
        if (W.p[0].reactor_t > 0.0f) {
            s->bgm = BGM_REACTOR;
        } else if (W.p[0].hammer_t > 0.0f) {
            s->bgm = BGM_HAMMER;
        } else if (W.pphase == PLAY_CLEAR || W.pphase == PLAY_BEACON_SLIDE) {
            s->bgm = BGM_VICTORY;
        } else if (W.pphase == PLAY_GAMEOVER) {
            s->bgm = BGM_NONE;
        } else {
            switch (W.lvl_theme) {
            case THEME_VAULT:    s->bgm = BGM_FAB; break;
            case THEME_STARBASE: s->bgm = BGM_ROCKET; break;
            case THEME_CLUSTER:  s->bgm = BGM_OVERLOAD; break;
            case THEME_ARENA:    s->bgm = BGM_CLASH; break;
            default:             s->bgm = BGM_RALLY; break;
            }
            s->hurry = (W.time_left > 0.0f && W.time_left < 40.0f);
        }
    }
}

void game_status(char *buf, int n)
{
    static const char *const MN[] = {"title", "stages", "play", "results", "menu", "dark"};
    const player_t *p = &W.p[0];
    snprintf(buf, (size_t)n,
             "mode=%s stage=%s hero=%s outfit=%s secret=%d alice=%d pos=%.1f,%.1f pow=%d climb=%d gpus=0x%X watts=%u score=%lu lives=%u cores=%u mp=%s linked=%d",
             W.mode < 6 ? MN[W.mode] : "?",
             STAGES[W.stage].code,
             HERO_NAMES[W.my_hero],
             OUTFIT_NAMES[W.my_hero][W.my_outfit],
             W.jensen_unlocked ? 1 : 0,
             W.alice_saved ? 1 : 0,
             p->x / TILE_SZ, p->y / TILE_SZ,
             p->power, p->climbing ? 1 : 0, p->gpus_mask,
             (unsigned)p->watts, (unsigned long)p->score,
             (unsigned)p->lives, (unsigned)p->cores,
             mp_state_name(), W.mp.linked ? 1 : 0);
}

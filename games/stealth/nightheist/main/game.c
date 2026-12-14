// Night Heist main state machine, career progression, hideout gear shop, menus, and flash persistence.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SAVE_MAGIC 0x31545348u /* "HST1" */
#define QN         32

game_t G;

static game_ev_t s_q[QN];
static int s_qh, s_qt;
static float s_acc;

void game_post(const game_ev_t *e)
{
    plat_lock();
    int n = (s_qt + 1) % QN;
    if (n != s_qh) { s_q[s_qt] = *e; s_qt = n; }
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
    bool ok = (s_qh != s_qt);
    if (ok) { *e = s_q[s_qh]; s_qh = (s_qh + 1) % QN; }
    plat_unlock();
    return ok;
}

void game_toast(const char *msg, uint8_t col, float dur)
{
    snprintf(G.toast, sizeof(G.toast), "%s", msg);
    G.toast_col = col;
    G.toast_t = dur;
}

void game_save_profile(void)
{
    G.save.magic = SAVE_MAGIC;
    plat_save(&G.save, sizeof(G.save));
}

void game_save_now(void)
{
    if (G.mode != MODE_TITLE) game_save_profile();
}

static void load_profile(void)
{
    memset(&G.save, 0, sizeof(G.save));
    G.save.magic = SAVE_MAGIC;
    G.save.sound = 2;
    save_data_t tmp;
    if (plat_load(&tmp, sizeof(tmp)) == sizeof(tmp) && tmp.magic == SAVE_MAGIC) {
        G.save = tmp;
        if (G.save.unlocked >= NUM_LEVELS) G.save.unlocked = NUM_LEVELS - 1;
        if (G.save.sound > 2) G.save.sound = 2;
    }
    plat_set_volume(G.save.sound);
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    s_qh = s_qt = 0;
    s_acc = 0;
    load_profile();
    G.sel_level = G.save.unlocked;
    G.mode = MODE_TITLE;
    G.mode_t = 0;
    levels_load(0); /* live isometric diorama behind Title screen! */
    float sx, sy;
    level_grid_to_iso(5.0f, 4.5f, &sx, &sy);
    G.cam_x = sx;
    G.cam_y = sy;
    plat_bgm(BGM_TITLE);
    plat_mp_auto();
}

/* Hideout shop upgrade pricing */
static int shop_cost(int idx)
{
    uint8_t lv = (idx == 0) ? G.save.up_boots :
                 (idx == 1) ? G.save.up_picks :
                 (idx == 2) ? G.save.up_emp : G.save.up_cloak;
    if (lv >= 3) return -1;
    static const int BASE[4] = {350, 400, 500, 450};
    return BASE[idx] * (lv + 1);
}

static void buy_upgrade(int idx)
{
    int cost = shop_cost(idx);
    if (cost < 0) { game_toast("MAX LEVEL!", P_GOLD, 1.3f); plat_sfx(SFX_EMPTY); return; }
    if ((int)G.save.cash < cost) { game_toast("NEED MORE CASH", P_RED, 1.4f); plat_sfx(SFX_EMPTY); return; }
    G.save.cash -= (uint32_t)cost;
    if (idx == 0) G.save.up_boots++;
    else if (idx == 1) G.save.up_picks++;
    else if (idx == 2) G.save.up_emp++;
    else G.save.up_cloak++;
    game_save_profile();
    plat_sfx(SFX_BUY);
    game_toast("UPGRADED!", P_EMERALD, 1.5f);
}

static void open_brief(int lvl)
{
    if (lvl < 0) lvl = 0;
    if (lvl > G.save.unlocked) {
        plat_sfx(SFX_EMPTY);
        game_toast("BEAT PREV HEIST!", P_RED, 1.5f);
        return;
    }
    G.sel_level = lvl;
    G.mode = MODE_BRIEF;
    G.mode_t = 0;
    plat_sfx(SFX_UI_CLICK);
}

static void on_tap(float x, float y)
{
    switch (G.mode) {
    case MODE_TITLE:
        plat_sfx(SFX_UI_CLICK);
        G.sel_level = G.save.unlocked;
        G.mode = MODE_SELECT;
        G.mode_t = 0;
        break;

    case MODE_SELECT:
        /* Left / Right arrows or bottom buttons */
        if (y >= 46 && y <= 104 && x < 42) {
            G.sel_level = (G.sel_level + NUM_LEVELS - 1) % NUM_LEVELS;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 46 && y <= 104 && x > 112) {
            G.sel_level = (G.sel_level + 1) % NUM_LEVELS;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 112) {
            if (x < LC) {
                G.mode = MODE_SHOP;
                G.mode_t = 0;
                plat_sfx(SFX_UI_CLICK);
            } else {
                open_brief(G.sel_level);
            }
        } else {
            open_brief(G.sel_level);
        }
        break;

    case MODE_BRIEF:
        if (y >= 112 && x < 58) {
            G.mode = MODE_SELECT;
            G.mode_t = 0;
            plat_sfx(SFX_UI_BACK);
        } else {
            play_start_level(G.sel_level);
        }
        break;

    case MODE_PLAY:
        /* Top-right Blueprint Map pill tap OR context action (Search / EMP) */
        if (y >= 18 && y <= 40 && x >= 92) {
            G.mode = MODE_MAP;
            G.mode_t = 0;
            plat_sfx(SFX_UI_CLICK);
        } else {
            play_action();
        }
        break;

    case MODE_MAP:
        G.mode = MODE_PLAY;
        G.mode_t = 0;
        plat_sfx(SFX_UI_BACK);
        break;

    case MODE_SHOP:
        if (y >= 122) {
            G.mode = MODE_SELECT;
            G.mode_t = 0;
            plat_sfx(SFX_UI_BACK);
        } else if (y >= 34 && y < 120) {
            int row = (int)((y - 34) / 21);
            if (row >= 0 && row < 4) buy_upgrade(row);
        }
        break;

    case MODE_PAUSE: {
        int row = (int)((y - 34) / 20);
        if (row == 0) {
            G.mode = G.prev_mode;
            G.mode_t = 0;
            plat_sfx(SFX_UI_BACK);
        } else if (row == 1) {
            G.mode = (G.prev_mode == MODE_PLAY) ? MODE_MAP : MODE_SHOP;
            G.mode_t = 0;
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 2) {
            G.mode = MODE_SELECT;
            G.mode_t = 0;
            plat_bgm(BGM_TITLE);
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 3) {
            G.save.sound = (uint8_t)((G.save.sound + 1) % 3);
            plat_set_volume(G.save.sound);
            game_save_profile();
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 4) {
            if (x < LC) {
                G.mode = MODE_MP_MENU;
                G.mode_t = 0;
                plat_sfx(SFX_UI_CLICK);
            } else {
                game_save_now();
                plat_open_library();
            }
        }
        break;
    }

    case MODE_MP_MENU: {
        int row = (int)((y - 38) / 20);
        if (row == 0) mp_set_mode(1);
        else if (row == 1) mp_set_mode(2);
        else if (row == 2) mp_set_mode(3);
        else if (row == 3) mp_set_mode(0);
        else { G.mode = MODE_PAUSE; G.mode_t = 0; }
        plat_sfx(SFX_UI_CLICK);
        break;
    }

    case MODE_COMPLETE:
        plat_sfx(SFX_UI_CLICK);
        if (y >= 108 && x < LC) {
            G.mode = MODE_SHOP;
            G.mode_t = 0;
        } else {
            if (G.level + 1 < NUM_LEVELS) G.sel_level = G.level + 1;
            G.mode = MODE_SELECT;
            G.mode_t = 0;
            plat_bgm(BGM_TITLE);
        }
        break;

    case MODE_BUSTED:
        plat_sfx(SFX_UI_CLICK);
        if (y >= 106 && x < LC) {
            G.mode = MODE_SELECT;
            G.mode_t = 0;
            plat_bgm(BGM_TITLE);
        } else {
            play_start_level(G.level);
        }
        break;
    }
}

static void handle_ev(const game_ev_t *e)
{
    switch (e->type) {
    case EV_TOUCH_DOWN:
        G.touch_down = true;
        G.tx0 = G.tx = e->x;
        G.ty0 = G.ty = e->y;
        G.touch_t = 0;
        G.touch_moved = false;
        break;
    case EV_TOUCH_MOVE:
        G.tx = e->x;
        G.ty = e->y;
        if (fabsf(G.tx - G.tx0) + fabsf(G.ty - G.ty0) > 8.0f) G.touch_moved = true;
        break;
    case EV_TOUCH_UP: {
        bool was_tap = G.touch_down && !G.touch_moved && G.touch_t < 0.35f;
        G.touch_down = false;
        G.touch_moved = false;
        if (was_tap) on_tap(e->x, e->y);
        break;
    }
    case EV_BOOT_DOWN:
        G.boot_down = true;
        G.boot_t = 0;
        G.boot_held_fired = false;
        break;
    case EV_BOOT_UP:
        if (G.boot_down && !G.boot_held_fired) {
            if (G.mode == MODE_PLAY) play_action();
            else if (G.mode == MODE_MAP) { G.mode = MODE_PLAY; plat_sfx(SFX_UI_BACK); }
            else on_tap(LC, 88);
        }
        G.boot_down = false;
        break;
    case EV_PWR_TAP:
        if (G.mode == MODE_PAUSE || G.mode == MODE_MP_MENU) {
            G.mode = G.prev_mode;
            plat_sfx(SFX_UI_BACK);
        } else if (G.mode == MODE_MAP) {
            G.mode = MODE_PLAY;
            plat_sfx(SFX_UI_BACK);
        } else {
            G.prev_mode = G.mode;
            G.mode = MODE_PAUSE;
            G.mode_t = 0;
            plat_sfx(SFX_UI_CLICK);
        }
        break;
    case EV_PWR_HOLD:
        game_save_now();
        plat_power_off();
        break;
    case EV_CMD_LEVEL:
        if (e->a >= 0 && e->a < NUM_LEVELS) {
            if (e->a > G.save.unlocked) G.save.unlocked = (uint8_t)e->a;
            play_start_level(e->a);
        }
        break;
    case EV_CMD_ACTION:
        play_action();
        break;
    case EV_CMD_MAP:
        if (G.mode == MODE_PLAY) G.mode = MODE_MAP;
        else if (G.mode == MODE_MAP) G.mode = MODE_PLAY;
        break;
    case EV_CMD_SHOP:
        G.mode = MODE_SHOP;
        G.mode_t = 0;
        break;
    case EV_CMD_WARP:
        G.px = (float)e->a * 0.1f;
        G.py = (float)e->b * 0.1f;
        break;
    case EV_CMD_MP:
        mp_set_mode(e->a);
        break;
    default:
        break;
    }
}

void game_tick(float now, float dt, const game_motion_t *m)
{
    (void)now;
    (void)m;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.0f) dt = 0.0f;

    game_ev_t e;
    while (pop_ev(&e)) handle_ev(&e);

    const float STEP = 1.0f / 60.0f;
    s_acc += dt;
    while (s_acc >= STEP) {
        s_acc -= STEP;
        G.t += STEP;
        G.mode_t += STEP;
        if (G.toast_t > 0) { G.toast_t -= STEP; if (G.toast_t < 0) G.toast_t = 0; }
        if (G.touch_down) G.touch_t += STEP;
        if (G.boot_down) {
            G.boot_t += STEP;
            if (!G.boot_held_fired && G.boot_t >= 0.42f) {
                G.boot_held_fired = true;
                if (G.mode == MODE_PLAY) { G.mode = MODE_MAP; plat_sfx(SFX_UI_CLICK); }
                else if (G.mode == MODE_MAP) { G.mode = MODE_PLAY; plat_sfx(SFX_UI_BACK); }
            }
        }

        mp_tick(STEP);

        if (G.mode == MODE_PLAY) {
            play_tick(STEP);
        } else if (G.mode == MODE_TITLE) {
            /* Gentle orbiting isometric diorama camera over Oak St. Cottage */
            float cx = 5.0f + cosf(G.t * 0.35f) * 1.4f;
            float cy = 4.6f + sinf(G.t * 0.35f) * 1.1f;
            level_grid_to_iso(cx, cy, &G.cam_x, &G.cam_y);
        }
    }
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }
int  game_brightness(void) { return 245; }
int  game_frame_ms(void) { return 16; }

void game_status(char *out, int n)
{
    static const char *const MN[] = {
        "title", "select", "brief", "play", "map", "pause", "shop", "complete", "busted", "mp"
    };
    snprintf(out, (size_t)n,
             "mode=%s lvl=%d/%d pos=%.1f,%.1f target=%d keys=%d,%d loot=%d/%d cash=%lu run=%d alert=%.2f stars=%d mp=%s",
             MN[G.mode % 10], G.level + 1, NUM_LEVELS, G.px, G.py,
             G.has_target ? 1 : 0, G.has_key_y ? 1 : 0, G.has_key_b ? 1 : 0,
             G.loot_count, G.loot_total, (unsigned long)G.save.cash, G.run_cash,
             G.alert_meter, G.save.stars[G.level], mp_state_str());
}

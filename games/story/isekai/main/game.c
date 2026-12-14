// Isekai Hero! main state machine, swipe/tap QTE input, Episode Select, Gag Gallery & persistence.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SAVE_MAGIC 0x314B5349u /* "ISK1" */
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
        if (G.save.unlocked >= NUM_EPISODES) G.save.unlocked = NUM_EPISODES - 1;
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
    G.sel_ep = G.save.unlocked;
    G.mode = MODE_TITLE;
    G.mode_t = 0;
    plat_bgm(BGM_OPENING);
    plat_mp_auto();
}

static qte_act_t zone_act_from_tap(float x, float y)
{
    /* During directional QTEs, allow 1-tap on the glowing edge zone in addition to swipes! */
    if (G.mode == MODE_PLAY && (G.phase == PH_QTE || (G.phase == PH_SETUP && G.ph_t >= G.ph_dur - 0.22f))) {
        qte_act_t want = (qte_act_t)EPISODES[G.ep].act[G.beat];
        if (want == ACT_TAP) return ACT_TAP;
        float dx = x - LC, dy = y - LC;
        if (fabsf(dx) > 16.0f || fabsf(dy) > 16.0f) {
            if (fabsf(dx) > fabsf(dy)) return dx < 0 ? ACT_LEFT : ACT_RIGHT;
            return dy < 0 ? ACT_UP : ACT_DOWN;
        }
    }
    return ACT_TAP;
}

static void on_tap(float x, float y)
{
    switch (G.mode) {
    case MODE_TITLE:
        plat_sfx(SFX_UI_CLICK);
        if (y >= 112 && x < LC) {
            G.sel_ep = G.save.unlocked;
            G.mode = MODE_EP_SELECT;
            G.mode_t = 0;
        } else {
            play_start_story(0);
        }
        break;

    case MODE_EP_SELECT:
        if (y >= 44 && y <= 104 && x < 38) {
            G.sel_ep = (G.sel_ep + NUM_EPISODES - 1) % NUM_EPISODES;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 44 && y <= 104 && x > 116) {
            G.sel_ep = (G.sel_ep + 1) % NUM_EPISODES;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 112) {
            if (x < LC) {
                G.mode = MODE_GAG_GALLERY;
                G.mode_t = 0;
                plat_sfx(SFX_UI_CLICK);
            } else if (G.sel_ep <= G.save.unlocked) {
                play_start_story(G.sel_ep);
            } else {
                plat_sfx(SFX_BONK);
                game_toast("BEAT PREV EP!", P_RED, 1.4f);
            }
        } else if (y >= 20 && y <= 34 && G.save.cleared) {
            G.save.turbo ^= 1;
            game_save_profile();
            plat_sfx(SFX_UI_CLICK);
            game_toast(G.save.turbo ? "TURBO 2X ON!" : "NORMAL SPEED", P_GOLD, 1.3f);
        } else if (G.sel_ep <= G.save.unlocked) {
            play_start_story(G.sel_ep);
        } else {
            plat_sfx(SFX_BONK);
            game_toast("LOCKED!", P_RED, 1.3f);
        }
        break;

    case MODE_GAG_GALLERY:
        if (y >= 44 && y <= 104 && x < 38) {
            G.sel_ep = (G.sel_ep + NUM_EPISODES - 1) % NUM_EPISODES;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 44 && y <= 104 && x > 116) {
            G.sel_ep = (G.sel_ep + 1) % NUM_EPISODES;
            plat_sfx(SFX_UI_CLICK);
        } else if (y >= 112 && x < LC) {
            G.mode = MODE_EP_SELECT;
            G.mode_t = 0;
            plat_sfx(SFX_UI_BACK);
        } else if (G.save.gags_seen & (1u << G.sel_ep)) {
            play_start_gag(G.sel_ep);
        } else {
            plat_sfx(SFX_BONK);
            game_toast("FAIL EP TO UNLOCK!", P_PINK, 1.5f);
        }
        break;

    case MODE_PLAY:
        play_input(zone_act_from_tap(x, y));
        break;

    case MODE_GAMEOVER:
        plat_sfx(SFX_UI_CLICK);
        if (y >= 106 && x < LC) {
            G.mode = MODE_EP_SELECT;
            G.mode_t = 0;
            plat_bgm(BGM_OPENING);
        } else {
            G.hearts = 3;
            play_start_story(G.ep);
        }
        break;

    case MODE_ENDING:
        plat_sfx(SFX_UI_CLICK);
        G.sel_ep = 0;
        G.mode = MODE_EP_SELECT;
        G.mode_t = 0;
        plat_bgm(BGM_OPENING);
        break;

    case MODE_PAUSE: {
        int row = (int)((y - 34) / 20);
        if (row == 0) {
            G.mode = G.prev_mode;
            plat_sfx(SFX_UI_BACK);
        } else if (row == 1) {
            G.mode = MODE_EP_SELECT;
            plat_bgm(BGM_OPENING);
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 2) {
            G.mode = MODE_GAG_GALLERY;
            plat_bgm(BGM_OPENING);
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 3) {
            G.save.sound = (uint8_t)((G.save.sound + 1) % 3);
            plat_set_volume(G.save.sound);
            game_save_profile();
            plat_sfx(SFX_UI_CLICK);
        } else if (row == 4) {
            if (x < LC) { G.mode = MODE_MP_MENU; plat_sfx(SFX_UI_CLICK); }
            else { game_save_now(); plat_open_library(); }
        }
        break;
    }

    case MODE_MP_MENU: {
        int row = (int)((y - 38) / 20);
        if (row == 0) mp_set_mode(1);
        else if (row == 1) mp_set_mode(2);
        else if (row == 2) mp_set_mode(3);
        else if (row == 3) mp_set_mode(0);
        else G.mode = MODE_PAUSE;
        plat_sfx(SFX_UI_CLICK);
        break;
    }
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
        G.swipe_fired = false;
        break;

    case EV_TOUCH_MOVE:
        G.tx = e->x;
        G.ty = e->y;
        if (G.touch_down && !G.swipe_fired && G.mode == MODE_PLAY) {
            float dx = G.tx - G.tx0, dy = G.ty - G.ty0;
            if (dx * dx + dy * dy >= 14.0f * 14.0f) {
                G.swipe_fired = true;
                qte_act_t act = (fabsf(dx) > fabsf(dy))
                                ? (dx < 0 ? ACT_LEFT : ACT_RIGHT)
                                : (dy < 0 ? ACT_UP : ACT_DOWN);
                play_input(act);
            }
        }
        break;

    case EV_TOUCH_UP: {
        if (G.touch_down && !G.swipe_fired) {
            float dx = e->x - G.tx0, dy = e->y - G.ty0;
            if (G.mode == MODE_PLAY && dx * dx + dy * dy >= 14.0f * 14.0f) {
                qte_act_t act = (fabsf(dx) > fabsf(dy))
                                ? (dx < 0 ? ACT_LEFT : ACT_RIGHT)
                                : (dy < 0 ? ACT_UP : ACT_DOWN);
                play_input(act);
            } else {
                on_tap(e->x, e->y);
            }
        }
        G.touch_down = false;
        G.swipe_fired = false;
        break;
    }

    case EV_BOOT_DOWN:
        if (G.mode == MODE_PLAY) play_input(ACT_TAP);
        else on_tap(LC, 88);
        break;

    case EV_PWR_TAP:
        if (G.mode == MODE_PAUSE || G.mode == MODE_MP_MENU) {
            G.mode = G.prev_mode;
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

    case EV_CMD_EP:
        if (e->a >= 0 && e->a < NUM_EPISODES) {
            if (e->a > G.save.unlocked) G.save.unlocked = (uint8_t)e->a;
            play_start_story(e->a);
        }
        break;

    case EV_CMD_INPUT:
        play_input((qte_act_t)e->a);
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
        mp_tick(STEP);
        if (G.mode == MODE_PLAY) play_tick(STEP);
    }
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }
int  game_brightness(void) { return 250; }
int  game_frame_ms(void) { return 16; }

void game_status(char *out, int n)
{
    static const char *const MN[] = {
        "title", "ep_select", "gags", "play", "gameover", "ending", "pause", "mp"
    };
    static const char *const PN[] = {"card", "setup", "qte", "win", "fail"};
    snprintf(out, (size_t)n,
             "mode=%s ep=%d/%d ph=%s beat=%d hearts=%d score=%d combo=%d gags=%d/12 rank=%d mp=%s",
             MN[G.mode % 8], G.ep + 1, NUM_EPISODES, PN[G.phase % 5], G.beat,
             G.hearts, G.score, G.combo, story_gags_count(), G.save.best_rank, mp_state_str());
}

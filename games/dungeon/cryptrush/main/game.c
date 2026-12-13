// Crypt Rush top-level state machine, input routing (touch thumbstick + BOOT/PWR), Class/Gear UI & Save.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

game_state_t G;

#define QLEN 32
static game_ev_t s_q[QLEN];
static int s_qh, s_qt;

uint32_t cr_rand(void)
{
    uint32_t x = G.rng ? G.rng : 0xC41975A1u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    G.rng = x;
    return x;
}

float cr_frand(void) { return (float)(cr_rand() & 0xFFFFu) / 65536.0f; }

void cr_banner(const char *a, const char *b, uint8_t col, float secs)
{
    snprintf(G.banner_a, sizeof(G.banner_a), "%.26s", a ? a : "");
    snprintf(G.banner_b, sizeof(G.banner_b), "%.26s", b ? b : "");
    G.banner_col = col;
    G.banner_t = secs;
}

void cr_set_bgm(bgm_t b)
{
    if (G.cur_bgm == b) return;
    G.cur_bgm = b;
    plat_bgm(G.sound_mode > 0 ? b : BGM_NONE);
}

void cr_sfx(sfx_t s)
{
    if (G.sound_mode > 0) plat_sfx(s);
}

static bool hit_rect(float x, float y, int rx, int ry, int rw, int rh)
{
    return x >= (float)rx && x < (float)(rx + rw) && y >= (float)ry && y < (float)(ry + rh);
}

void game_save_now(void)
{
    G.sv.sound_mode = (uint8_t)G.sound_mode;
    plat_save_write(&G.sv, sizeof(G.sv));
    G.dirty_save = false;
    G.save_cd = 1.0f;
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    s_qh = s_qt = 0;
    gfx_init_palette();
    G.rng = 0x51A7C0DEu;
    loot_init_save(&G.sv);

    save_rec_t tmp;
    if (plat_save_read(&tmp, sizeof(tmp)) == sizeof(tmp) && tmp.ver == 1 && tmp.cls < CLS_COUNT) {
        G.sv = tmp;
        for (int i = 0; i < CLS_COUNT; i++) {
            G.sv.wep_mask[i] |= 0x01;
            G.sv.arm_mask[i] |= 0x01;
            if (G.sv.eq_wep[i] >= LOOT_TIERS) G.sv.eq_wep[i] = 0;
            if (G.sv.eq_arm[i] >= LOOT_TIERS) G.sv.eq_arm[i] = 0;
        }
    }
    G.sound_mode = G.sv.sound_mode <= 2 ? G.sv.sound_mode : 2;
    plat_set_volume_mode(G.sound_mode);
    G.gyro_ctrl = true;       /* Gyro / tilt movement enabled by default! */
    G.gyro_need_zero = true;
    G.ui_cls = G.sv.cls;
    G.p[0].cls = G.sv.cls;
    G.p[0].wep = G.sv.eq_wep[G.sv.cls];
    G.p[0].arm = G.sv.eq_arm[G.sv.cls];
    loot_apply_player_stats(&G.p[0], true);

    G.mode = MODE_TITLE;
    G.mode_t = 0;
    cr_set_bgm(BGM_TITLE);
}

void game_post(const game_ev_t *ev)
{
    if (!ev) return;
    int nxt = (s_qt + 1) % QLEN;
    if (nxt == s_qh) s_qh = (s_qh + 1) % QLEN;
    s_q[s_qt] = *ev;
    s_qt = nxt;
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = a, .b = b};
    game_post(&e);
}

static void start_game_or_coop(uint8_t cls, int floor)
{
    G.sv.cls = cls;
    G.dirty_save = true;
    play_start_run(cls, floor);
    if (G.mp_active) mp_send_start(floor, G.rng);
}

static void on_tap(float x, float y)
{
    switch (G.mode) {
    case MODE_TITLE:
        if (hit_rect(x, y, 28, 72, 99, 19)) {
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = G.sv.cls;
            G.mode = MODE_CLASS;
            G.mode_t = 0;
        } else if (hit_rect(x, y, 28, 94, 48, 17)) {
            cr_sfx(SFX_UI_CLICK);
            G.prev_mode = MODE_TITLE;
            G.mode = MODE_MP;
            G.mode_t = 0;
        } else if (hit_rect(x, y, 79, 94, 48, 17)) {
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = G.sv.cls;
            G.prev_mode = MODE_TITLE;
            G.mode = MODE_GEAR;
            G.mode_t = 0;
        } else if (hit_rect(x, y, 42, 115, 71, 16)) {
            cr_sfx(SFX_UI_CLICK);
            G.prev_mode = MODE_TITLE;
            G.help_page = 0;
            G.mode = MODE_HELP;
            G.mode_t = 0;
        }
        break;

    case MODE_CLASS:
        /* Left / Right arrows to cycle 4 Hero Classes */
        if (hit_rect(x, y, 16, 40, 26, 36)) {
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = (G.ui_cls + CLS_COUNT - 1) % CLS_COUNT;
            G.sv.cls = (uint8_t)G.ui_cls;
            G.p[0].cls = G.sv.cls;
            G.p[0].wep = G.sv.eq_wep[G.sv.cls];
            G.p[0].arm = G.sv.eq_arm[G.sv.cls];
            if (G.mp_active) mp_send_hello();
        } else if (hit_rect(x, y, 113, 40, 26, 36)) {
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = (G.ui_cls + 1) % CLS_COUNT;
            G.sv.cls = (uint8_t)G.ui_cls;
            G.p[0].cls = G.sv.cls;
            G.p[0].wep = G.sv.eq_wep[G.sv.cls];
            G.p[0].arm = G.sv.eq_arm[G.sv.cls];
            if (G.mp_active) mp_send_hello();
        } else if (hit_rect(x, y, 28, 97, 99, 18)) {
            cr_sfx(SFX_UI_CLICK);
            start_game_or_coop((uint8_t)G.ui_cls, 0);
        } else if (hit_rect(x, y, 30, 118, 46, 16)) {
            cr_sfx(SFX_UI_CLICK);
            G.prev_mode = MODE_CLASS;
            G.mode = MODE_GEAR;
            G.mode_t = 0;
        } else if (hit_rect(x, y, 79, 118, 46, 16)) {
            cr_sfx(SFX_UI_BACK);
            G.mode = MODE_TITLE;
            G.mode_t = 0;
        }
        break;

    case MODE_GEAR:
        /* Class tabs at top (4 compact buttons y=22..36) */
        for (int c = 0; c < CLS_COUNT; c++) {
            if (hit_rect(x, y, 25 + c * 27, 23, 25, 14)) {
                cr_sfx(SFX_UI_CLICK);
                G.ui_cls = c;
                return;
            }
        }
        /* Weapon tier buttons (y=56..72) */
        for (int t = 0; t < LOOT_TIERS; t++) {
            if (hit_rect(x, y, 22 + t * 28, 56, 26, 16)) {
                if (G.sv.wep_mask[G.ui_cls] & (1u << t)) {
                    cr_sfx(SFX_UI_CLICK);
                    G.sv.eq_wep[G.ui_cls] = (uint8_t)t;
                    if (G.ui_cls == G.p[0].cls) {
                        G.p[0].wep = (uint8_t)t;
                        if (G.mp_active) mp_send_hello();
                    }
                    G.dirty_save = true;
                } else {
                    cr_sfx(SFX_UI_BACK);
                    cr_banner("LOCKED WEAPON", "OPEN CHESTS!", P_ORANGE, 1.5f);
                }
                return;
            }
        }
        /* Armor tier buttons (y=93..109) */
        for (int t = 0; t < LOOT_TIERS; t++) {
            if (hit_rect(x, y, 22 + t * 28, 93, 26, 16)) {
                if (G.sv.arm_mask[G.ui_cls] & (1u << t)) {
                    cr_sfx(SFX_UI_CLICK);
                    G.sv.eq_arm[G.ui_cls] = (uint8_t)t;
                    if (G.ui_cls == G.p[0].cls) {
                        G.p[0].arm = (uint8_t)t;
                        loot_apply_player_stats(&G.p[0], false);
                        if (G.mp_active) mp_send_hello();
                    }
                    G.dirty_save = true;
                } else {
                    cr_sfx(SFX_UI_BACK);
                    cr_banner("LOCKED ARMOR", "OPEN CHESTS!", P_ORANGE, 1.5f);
                }
                return;
            }
        }
        /* Back button (y=117..133) */
        if (hit_rect(x, y, 47, 117, 61, 16)) {
            cr_sfx(SFX_UI_BACK);
            G.mode = G.prev_mode;
            G.mode_t = 0;
        }
        break;

    case MODE_MAP:
        /* Tap anywhere on the Explored Map overlay to return immediately to combat! */
        cr_sfx(SFX_UI_BACK);
        G.mode = MODE_PLAY;
        break;

    case MODE_MENU:
        if (hit_rect(x, y, 30, 26, 95, 15)) { /* RESUME */
            cr_sfx(SFX_UI_CLICK);
            G.mode = MODE_PLAY;
        } else if (hit_rect(x, y, 30, 43, 46, 15)) { /* GEAR */
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = G.p[0].cls;
            G.prev_mode = MODE_MENU;
            G.mode = MODE_GEAR;
        } else if (hit_rect(x, y, 79, 43, 46, 15)) { /* ROLE */
            cr_sfx(SFX_UI_CLICK);
            G.ui_cls = G.p[0].cls;
            G.mode = MODE_CLASS;
        } else if (hit_rect(x, y, 30, 60, 46, 15)) { /* GYRO / DRAG toggle */
            G.gyro_ctrl = !G.gyro_ctrl;
            if (G.gyro_ctrl) G.gyro_need_zero = true;
            cr_sfx(SFX_UI_CLICK);
        } else if (hit_rect(x, y, 79, 60, 46, 15)) { /* SOUND */
            G.sound_mode = (G.sound_mode + 1) % 3;
            plat_set_volume_mode(G.sound_mode);
            plat_bgm(G.sound_mode > 0 ? G.cur_bgm : BGM_NONE);
            G.dirty_save = true;
            cr_sfx(SFX_UI_CLICK);
        } else if (hit_rect(x, y, 30, 77, 46, 15)) { /* 2P BLE */
            cr_sfx(SFX_UI_CLICK);
            G.prev_mode = MODE_MENU;
            G.mode = MODE_MP;
        } else if (hit_rect(x, y, 79, 77, 46, 15)) { /* HELP */
            cr_sfx(SFX_UI_CLICK);
            G.prev_mode = MODE_MENU;
            G.help_page = 0;
            G.mode = MODE_HELP;
        } else if (hit_rect(x, y, 30, 94, 95, 15)) { /* ZERO TILT */
            G.gyro_ctrl = true;
            G.gyro_need_zero = true;
            cr_sfx(SFX_UI_CLICK);
            G.mode = MODE_PLAY;
            cr_banner("TILT ZEROED!", "TILT TO MOVE!", P_CYAN, 1.5f);
        } else if (hit_rect(x, y, 30, 111, 95, 16)) { /* LIBRARY */
            cr_sfx(SFX_UI_BACK);
            game_save_now();
            plat_return_to_library();
        }
        break;

    case MODE_MP:
        if (hit_rect(x, y, 28, 46, 99, 18)) {
            cr_sfx(SFX_UI_CLICK);
            mp_start(3); /* Auto-Pair */
        } else if (hit_rect(x, y, 28, 67, 48, 16)) {
            cr_sfx(SFX_UI_CLICK);
            mp_start(1); /* Host */
        } else if (hit_rect(x, y, 79, 67, 48, 16)) {
            cr_sfx(SFX_UI_CLICK);
            mp_start(2); /* Join */
        } else if (hit_rect(x, y, 28, 86, 99, 17)) {
            cr_sfx(SFX_UI_CLICK);
            if (G.mp_active) {
                start_game_or_coop(G.sv.cls, 0);
            } else {
                mp_stop();
            }
        } else if (hit_rect(x, y, 47, 114, 61, 16)) {
            cr_sfx(SFX_UI_BACK);
            G.mode = G.prev_mode;
            G.mode_t = 0;
        }
        break;

    case MODE_HELP:
        if (hit_rect(x, y, 28, 116, 46, 16)) {
            cr_sfx(SFX_UI_CLICK);
            G.help_page = (G.help_page + 1) % 3;
        } else if (hit_rect(x, y, 80, 116, 46, 16)) {
            cr_sfx(SFX_UI_BACK);
            G.mode = G.prev_mode;
            G.mode_t = 0;
        }
        break;

    case MODE_FLOOR_CLEAR:
        if (G.mode_t > 0.35f) {
            cr_sfx(SFX_UI_CLICK);
            int next_f = G.floor + 1;
            play_enter_floor(next_f);
            if (G.mp_active) mp_send_start(next_f, G.rng);
        }
        break;

    case MODE_GAMEOVER:
    case MODE_VICTORY:
        if (G.mode_t > 0.45f) {
            if (hit_rect(x, y, 28, 92, 99, 18)) {
                cr_sfx(SFX_UI_CLICK);
                if (G.mode == MODE_VICTORY) start_game_or_coop(G.p[0].cls, G.floor + 1); /* Endless! */
                else start_game_or_coop(G.p[0].cls, G.floor);
            } else if (hit_rect(x, y, 28, 113, 48, 16)) {
                cr_sfx(SFX_UI_CLICK);
                G.ui_cls = G.p[0].cls;
                G.mode = MODE_CLASS;
            } else if (hit_rect(x, y, 79, 113, 48, 16)) {
                cr_sfx(SFX_UI_BACK);
                G.mode = MODE_TITLE;
                cr_set_bgm(BGM_TITLE);
            }
        }
        break;

    default:
        break;
    }
}

static void drain_events(void)
{
    while (s_qh != s_qt) {
        game_ev_t e = s_q[s_qh];
        s_qh = (s_qh + 1) % QLEN;

        switch (e.type) {
        case EV_TOUCH_DOWN:
            G.touch = true;
            G.tx0 = G.tx = e.x;
            G.ty0 = G.ty = e.y;
            if (G.mode == MODE_PLAY) {
                /* Lower-right ACT! button triggers Class Role Action Skill! */
                if (hit_rect(e.x, e.y, 96, 106, 44, 28)) {
                    play_trigger_skill(0);
                    G.stick_active = false;
                    G.atk_hold = false;
                } else if (hit_rect(e.x, e.y, 16, 106, 44, 28)) {
                    /* Lower-left MAP button toggles Explored Dungeon Map! */
                    cr_sfx(SFX_UI_CLICK);
                    G.mode = MODE_MAP;
                    G.mode_t = 0;
                    G.stick_active = false;
                    G.atk_hold = false;
                } else if (G.gyro_ctrl) {
                    /* Default GYRO mode: tap anywhere on dungeon to ATTACK! */
                    float dx = e.x - (float)LC, dy = e.y - (float)LC;
                    float d = sqrtf(dx * dx + dy * dy);
                    if (d > 8.0f) {
                        G.p[0].fx = dx / d;
                        G.p[0].fy = dy / d;
                    }
                    G.atk_tap = true;
                    G.atk_hold = true;
                    G.stick_active = false;
                } else {
                    /* Optional DRAG mode: drag to move, tap to attack */
                    G.atk_tap = true;
                    G.atk_hold = true;
                    G.stick_active = true;
                    G.move_x = G.move_y = 0;
                }
            } else if (G.mode == MODE_FLOOR_INTRO) {
                G.mode = MODE_PLAY;
            } else {
                on_tap(e.x, e.y);
            }
            break;

        case EV_TOUCH_MOVE:
            G.tx = e.x;
            G.ty = e.y;
            if (G.mode == MODE_PLAY && !G.gyro_ctrl && G.stick_active) {
                float dx = e.x - G.tx0, dy = e.y - G.ty0;
                float d = sqrtf(dx * dx + dy * dy);
                if (d > 4.0f) {
                    float n = d > 22.0f ? 22.0f : d;
                    G.move_x = (dx / d) * (n / 22.0f);
                    G.move_y = (dy / d) * (n / 22.0f);
                } else {
                    G.move_x = G.move_y = 0;
                }
            }
            break;

        case EV_TOUCH_UP:
            G.touch = false;
            G.stick_active = false;
            G.atk_hold = false;
            G.move_x = G.move_y = 0;
            break;

        case EV_BOOT_DOWN:
            G.boot_down = true;
            if (G.mode == MODE_PLAY) {
                play_trigger_skill(0);
            } else if (G.mode == MODE_MAP) {
                cr_sfx(SFX_UI_BACK);
                G.mode = MODE_PLAY;
            } else if (G.mode == MODE_CLASS) {
                G.ui_cls = (G.ui_cls + 1) % CLS_COUNT;
                G.sv.cls = (uint8_t)G.ui_cls;
                cr_sfx(SFX_UI_CLICK);
            } else if (G.mode == MODE_TITLE) {
                G.ui_cls = G.sv.cls;
                G.mode = MODE_CLASS;
                cr_sfx(SFX_UI_CLICK);
            }
            break;

        case EV_BOOT_UP:
            G.boot_down = false;
            break;

        case EV_PWR_TAP:
            if (G.mode == MODE_PLAY) {
                cr_sfx(SFX_UI_CLICK);
                G.mode = MODE_MENU;
                G.mode_t = 0;
                G.move_x = G.move_y = 0;
                G.stick_active = false;
                G.atk_hold = false;
            } else if (G.mode == MODE_MAP || G.mode == MODE_MENU) {
                cr_sfx(SFX_UI_BACK);
                G.mode = MODE_PLAY;
            } else if (G.mode == MODE_GEAR || G.mode == MODE_HELP || G.mode == MODE_MP) {
                cr_sfx(SFX_UI_BACK);
                G.mode = G.prev_mode;
            } else if (G.mode == MODE_CLASS) {
                cr_sfx(SFX_UI_BACK);
                G.mode = MODE_TITLE;
            }
            break;

        case EV_PWR_HOLD:
            /* Universal Hold PWR (1.5s): save progress when past title & cleanly power off! */
            if (G.in_run || G.dirty_save) game_save_now();
            G.mode = MODE_DARK;
            plat_power_off();
            break;

        case EV_KEY_DIR:
            G.key_dx = e.a;
            G.key_dy = e.b;
            break;

        case EV_CMD_START:
            start_game_or_coop((uint8_t)(e.a & 3), e.b >= 0 ? e.b : 0);
            break;

        case EV_CMD_MP:
            if (e.a == 0) mp_stop();
            else mp_start(e.a);
            break;

        case EV_CMD_SKILL:
            if (G.mode == MODE_PLAY) play_trigger_skill(0);
            break;

        case EV_CMD_CHEST:
            {
                uint8_t c = 0, tr = 0; bool arm = false; int gld = 0;
                loot_open_chest(e.a != 0, &c, &arm, &tr, &gld);
                if (tr < LOOT_TIERS) {
                    const char *iname = arm ? loot_armor(c, tr)->name : loot_weapon(c, tr)->name;
                    cr_banner(arm ? "ARMOR UNLOCKED!" : "WEAPON UNLOCKED!", iname, P_GOLD, 2.5f);
                }
            }
            break;

        case EV_CMD_ATTACK:
            if (G.mode == MODE_PLAY) {
                G.atk_tap = true;
                play_trigger_attack();
            }
            break;

        case EV_CMD_MAP:
            if (G.mode == MODE_PLAY) { G.mode = MODE_MAP; G.mode_t = 0; }
            else if (G.mode == MODE_MAP) { G.mode = MODE_PLAY; }
            break;
        }
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0.0f) dt = 0.0f;
    G.t = t;
    G.mode_t += dt;
    if (G.banner_t > 0) G.banner_t = fmaxf(0, G.banner_t - dt);

    /* Update smooth relative tilt vector from QMI8658 IMU (default movement control!) */
    if (m && m->valid) {
        if (G.gyro_need_zero) {
            G.gx0 = m->gx;
            G.gy0 = m->gy;
            G.gyro_need_zero = false;
        }
        float rx = m->gx - G.gx0;
        float ry = m->gy - G.gy0;
        float r = sqrtf(rx * rx + ry * ry);
        const float dead = 0.07f;
        const float full = 0.30f;
        if (r > dead) {
            float mag = (r - dead) / (full - dead);
            if (mag > 1.0f) mag = 1.0f;
            G.tilt_x = (rx / r) * mag;
            G.tilt_y = (ry / r) * mag;
        } else {
            G.tilt_x = 0.0f;
            G.tilt_y = 0.0f;
        }
    } else {
        G.tilt_x = 0.0f;
        G.tilt_y = 0.0f;
    }

    drain_events();
    mp_tick(dt);

    if (G.mode == MODE_FLOOR_INTRO && G.mode_t >= 1.55f) {
        G.mode = MODE_PLAY;
        G.mode_t = 0;
    } else if (G.mode == MODE_PLAY) {
        play_tick(dt);
    }

    /* Debounced autosave to flash */
    if (G.save_cd > 0) G.save_cd = fmaxf(0, G.save_cd - dt);
    if (G.dirty_save && G.save_cd <= 0) game_save_now();
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }

int game_frame_ms(void)
{
    if (G.mode == MODE_DARK) return 200;
    return (G.mode == MODE_PLAY || G.mode == MODE_FLOOR_INTRO) ? 16 : 33;
}

uint8_t game_brightness(void) { return G.mode == MODE_DARK ? 0 : 0xD8; }

void game_status(char *buf, int n)
{
    static const char *const MN[] = {
        "TITLE", "CLASS", "INTRO", "PLAY", "MAP", "GEAR", "MENU",
        "HELP", "MP", "CLEAR", "OVER", "WIN", "DARK"
    };
    const class_info_t *ci = loot_class_info(G.p[0].cls);
    const weapon_def_t *wp = loot_weapon(G.p[0].cls, G.p[0].wep);
    const armor_def_t  *ar = loot_armor(G.p[0].cls, G.p[0].arm);
    snprintf(buf, (size_t)n,
             "mode=%s fl=%d cls=%s wep=%s(%d) arm=%s(%d) hp=%d/%d gold=%lu keys=%d kills=%d chests=%lu boss=%d/%d mp=%d ctrl=%s",
             G.mode < 13 ? MN[G.mode] : "?",
             G.floor + 1, ci->name, wp->name, G.p[0].wep, ar->name, G.p[0].arm,
             G.p[0].hp, G.p[0].max_hp, (unsigned long)G.sv.gold, G.keys,
             G.run_kills, (unsigned long)G.sv.chests,
             G.boss.hp, G.boss.max_hp, G.mp_active ? 1 : 0, G.gyro_ctrl ? "GYRO" : "DRAG");
}

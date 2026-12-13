// Warp Drift top-level state machine, QMI8658 Gyro/Tilt flight & watch-first input routing.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

wd_state_t W;

uint32_t wd_rand(void)
{
    uint32_t x = W.rng ? W.rng : 0x5A17C391u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    W.rng = x;
    return x;
}

float wd_frand(void)
{
    return (float)(wd_rand() & 0xFFFFu) / 65536.0f;
}

void wd_banner(const char *a, const char *b, uint8_t col, float secs)
{
    snprintf(W.banner_a, sizeof(W.banner_a), "%s", a ? a : "");
    snprintf(W.banner_b, sizeof(W.banner_b), "%s", b ? b : "");
    W.banner_col = col;
    W.banner_t = secs;
}

void wd_sfx(sfx_t s)
{
    if (W.sound_mode == 0) return;
    plat_sfx(s);
}

void wd_set_bgm(bgm_t b)
{
    if (W.cur_bgm == b) return;
    W.cur_bgm = b;
    plat_bgm(W.sound_mode == 2 ? b : BGM_NONE);
}

static bool hit_rect(float tx, float ty, int x, int y, int w, int h)
{
    return tx >= (float)x && tx <= (float)(x + w) && ty >= (float)y && ty <= (float)(y + h);
}

static void save_load(void)
{
    memset(&W.sv, 0, sizeof(W.sv));
    W.sv.ver = 1;
    W.sv.sound_mode = 2;
    save_rec_t tmp;
    if (plat_save_read(&tmp, sizeof(tmp)) == sizeof(tmp) && tmp.ver == 1) {
        W.sv = tmp;
    }
    if (W.sv.ship >= SHIP_COUNT) W.sv.ship = SHIP_VANGUARD;
    if (W.sv.sound_mode > 2) W.sv.sound_mode = 2;
    W.ui_ship = W.sv.ship;
    W.sound_mode = W.sv.sound_mode;
    plat_set_volume_mode(W.sound_mode);
}

void game_save_now(void)
{
    W.sv.ver = 1;
    W.sv.sound_mode = (uint8_t)W.sound_mode;
    plat_save_write(&W.sv, sizeof(W.sv));
    W.dirty_save = false;
    W.save_cd = 2.0f;
}

static void buy_upgrade(uint8_t *lv, const char *label)
{
    int cost = ship_upgrade_cost(*lv);
    if (cost <= 0) {
        wd_sfx(SFX_UI_BACK);
        wd_banner(label, "ALREADY MAX LV 4!", P_CYAN, 1.4f);
        return;
    }
    if (W.scrap < cost) {
        wd_sfx(SFX_UI_BACK);
        wd_banner("NEED MORE SCRAP", "CRUSH ASTEROIDS!", P_RED, 1.4f);
        return;
    }
    W.scrap -= cost;
    (*lv)++;
    ship_apply_upgrades(&W.p[0], false);
    wd_sfx(SFX_UPGRADE);
    char b[28];
    snprintf(b, sizeof(b), "%s NOW LV %d!", label, *lv);
    wd_banner("SYSTEM UPGRADED", b, P_GOLD, 1.5f);
}

static void handle_tap(float x, float y)
{
    switch (W.mode) {
    case MODE_TITLE:
        if (hit_rect(x, y, 22, 88, 111, 22)) {
            wd_sfx(SFX_UI_CLICK);
            W.mp_want_duel = false;
            W.mode = MODE_SHIP;
            W.mode_t = 0.0f;
        } else if (hit_rect(x, y, 22, 114, 54, 18)) {
            wd_sfx(SFX_UI_CLICK);
            W.mode = MODE_MP;
            W.mode_t = 0.0f;
        } else if (hit_rect(x, y, 79, 114, 54, 18)) {
            wd_sfx(SFX_UI_CLICK);
            W.prev_mode = MODE_TITLE;
            W.help_page = 0;
            W.mode = MODE_HELP;
            W.mode_t = 0.0f;
        } else {
            wd_sfx(SFX_UI_CLICK);
            W.mode = MODE_SHIP;
            W.mode_t = 0.0f;
        }
        break;

    case MODE_SHIP:
        if (hit_rect(x, y, 12, 46, 26, 36)) {
            wd_sfx(SFX_UI_CLICK);
            W.ui_ship = (W.ui_ship + SHIP_COUNT - 1) % SHIP_COUNT;
        } else if (hit_rect(x, y, 117, 46, 26, 36)) {
            wd_sfx(SFX_UI_CLICK);
            W.ui_ship = (W.ui_ship + 1) % SHIP_COUNT;
        } else if (hit_rect(x, y, 22, 112, 111, 22)) {
            wd_sfx(SFX_WARP);
            if (W.mp_want_duel) {
                play_start_duel((uint8_t)W.ui_ship);
                if (W.mp_active && W.mp_is_host) mp_send_start(true, 0, 0, W.rng);
            } else {
                play_start_campaign((uint8_t)W.ui_ship);
            }
        }
        break;

    case MODE_SECTOR:
        /* Shop shortcut button at bottom-left, Launch/Jump button at bottom-right */
        if (hit_rect(x, y, 28, 116, 48, 19)) {
            wd_sfx(SFX_UI_CLICK);
            W.prev_mode = MODE_SECTOR;
            W.mode = MODE_SHOP;
            W.mode_t = 0.0f;
            W.banner_t = 0.0f;
            break;
        }
        if (hit_rect(x, y, 78, 116, 49, 19)) {
            if (W.sel_bcn >= 0 && sector_can_jump(W.cur_bcn, W.sel_bcn)) {
                int target = W.sel_bcn;
                if (W.mp_active && W.mp_is_host) mp_send_start(false, W.sector, target, W.rng);
                sector_enter_beacon(target);
            } else {
                wd_sfx(SFX_UI_BACK);
                wd_banner("PICK A BEACON", "TAP CONNECTED NODE", P_GOLD, 1.4f);
            }
            break;
        }
        /* Tap directly on a connected beacon node! */
        for (int i = 0; i < MAX_BEACONS; i++) {
            float dx = x - (float)W.beacons[i].x;
            float dy = y - (float)W.beacons[i].y;
            if (dx * dx + dy * dy <= 14.0f * 14.0f) {
                if (sector_can_jump(W.cur_bcn, i)) {
                    if (W.sel_bcn == i) {
                        if (W.mp_active && W.mp_is_host) mp_send_start(false, W.sector, i, W.rng);
                        sector_enter_beacon(i);
                    } else {
                        W.sel_bcn = i;
                        wd_sfx(SFX_UI_CLICK);
                    }
                } else if (i != W.cur_bcn) {
                    wd_sfx(SFX_UI_BACK);
                }
                break;
            }
        }
        break;

    case MODE_SHOP:
        if (hit_rect(x, y, 16, 40, 60, 22)) {
            buy_upgrade(&W.p[0].lv_wep, "WEAPONS");
        } else if (hit_rect(x, y, 79, 40, 60, 22)) {
            buy_upgrade(&W.p[0].lv_shd, "SHIELDS");
        } else if (hit_rect(x, y, 16, 66, 60, 22)) {
            buy_upgrade(&W.p[0].lv_eng, "ENGINES");
        } else if (hit_rect(x, y, 79, 66, 60, 22)) {
            buy_upgrade(&W.p[0].lv_rct, "REACTOR");
        } else if (hit_rect(x, y, 18, 92, 119, 18)) {
            if (W.p[0].hull >= W.p[0].max_hull) {
                wd_sfx(SFX_UI_BACK);
                wd_banner("HULL FULL", "NO REPAIRS NEEDED", P_GREEN, 1.2f);
            } else if (W.scrap < 10) {
                wd_sfx(SFX_UI_BACK);
                wd_banner("NEED 10 SCRAP", "CRUSH ASTEROIDS!", P_RED, 1.2f);
            } else {
                W.scrap -= 10;
                W.p[0].hull += 35;
                if (W.p[0].hull > W.p[0].max_hull) W.p[0].hull = W.p[0].max_hull;
                wd_sfx(SFX_UPGRADE);
                wd_banner("HULL REPAIRED", "+35 HULL RESTORED!", P_GREEN, 1.3f);
            }
        } else if (hit_rect(x, y, 36, 116, 83, 18)) {
            wd_sfx(SFX_UI_CLICK);
            W.mode = (W.prev_mode == MODE_MENU) ? MODE_PLAY : MODE_SECTOR;
            W.mode_t = 0.0f;
            if (W.mode == MODE_PLAY) W.gyro_need_zero = true;
        }
        break;

    case MODE_MENU:
        if (hit_rect(x, y, 18, 32, 58, 20)) {
            wd_sfx(SFX_UI_CLICK);
            W.mode = W.prev_mode;
            W.mode_t = 0.0f;
            if (W.mode == MODE_PLAY) W.gyro_need_zero = true;
        } else if (hit_rect(x, y, 79, 32, 58, 20)) {
            wd_sfx(SFX_UI_CLICK);
            W.prev_mode = MODE_MENU;
            W.mode = MODE_SHOP;
            W.mode_t = 0.0f;
        } else if (hit_rect(x, y, 18, 56, 58, 20)) {
            W.gyro_ctrl = !W.gyro_ctrl;
            W.gyro_need_zero = W.gyro_ctrl;
            wd_sfx(SFX_UI_CLICK);
            wd_banner(W.gyro_ctrl ? "GYRO FLIGHT" : "DRAG FLIGHT",
                      W.gyro_ctrl ? "TILT TO FLY, TAP FIRE" : "DRAG STEER, TAP FIRE", P_CYAN, 1.5f);
        } else if (hit_rect(x, y, 79, 56, 58, 20)) {
            W.gyro_need_zero = true;
            wd_sfx(SFX_UI_CLICK);
            wd_banner("TILT ZEROED", "NEUTRAL ANGLE SET", P_GREEN, 1.3f);
        } else if (hit_rect(x, y, 18, 80, 58, 20)) {
            wd_sfx(SFX_UI_CLICK);
            W.mode = MODE_MP;
            W.mode_t = 0.0f;
        } else if (hit_rect(x, y, 79, 80, 58, 20)) {
            W.sound_mode = (W.sound_mode + 1) % 3;
            plat_set_volume_mode(W.sound_mode);
            plat_bgm(W.sound_mode == 2 ? W.cur_bgm : BGM_NONE);
            W.dirty_save = true;
            wd_sfx(SFX_UI_CLICK);
        } else if (hit_rect(x, y, 18, 104, 58, 18)) {
            wd_sfx(SFX_UI_CLICK);
            W.prev_mode = MODE_MENU;
            W.help_page = 0;
            W.mode = MODE_HELP;
            W.mode_t = 0.0f;
        } else if (hit_rect(x, y, 79, 104, 58, 18)) {
            game_save_now();
            plat_return_to_library();
        }
        break;

    case MODE_MP:
        if (hit_rect(x, y, 18, 42, 58, 22)) {
            wd_sfx(SFX_UI_CLICK);
            W.mp_want_duel = false;
            mp_start(3); /* Auto BLE pair for Co-Op */
        } else if (hit_rect(x, y, 79, 42, 58, 22)) {
            wd_sfx(SFX_UI_CLICK);
            W.mp_want_duel = true;
            mp_start(3); /* Auto BLE pair for 1v1 Duel */
        } else if (hit_rect(x, y, 18, 68, 58, 20)) {
            wd_sfx(SFX_UI_CLICK);
            mp_start(1); /* Host */
        } else if (hit_rect(x, y, 79, 68, 58, 20)) {
            wd_sfx(SFX_UI_CLICK);
            mp_start(2); /* Join */
        } else if (hit_rect(x, y, 20, 92, 115, 20)) {
            wd_sfx(SFX_WARP);
            if (W.mp_want_duel) {
                play_start_duel((uint8_t)W.ui_ship);
                if (W.mp_active && W.mp_is_host) mp_send_start(true, 0, 0, W.rng);
            } else {
                W.mode = MODE_SHIP;
                W.mode_t = 0.0f;
            }
        } else if (hit_rect(x, y, 42, 116, 71, 18)) {
            wd_sfx(SFX_UI_BACK);
            W.mode = W.in_run ? MODE_PLAY : MODE_TITLE;
            W.mode_t = 0.0f;
        }
        break;

    case MODE_HELP:
        if (hit_rect(x, y, 22, 118, 52, 18)) {
            wd_sfx(SFX_UI_CLICK);
            W.help_page = (W.help_page + 1) % 3;
        } else if (hit_rect(x, y, 81, 118, 52, 18)) {
            wd_sfx(SFX_UI_BACK);
            W.mode = W.prev_mode;
            W.mode_t = 0.0f;
        } else {
            wd_sfx(SFX_UI_CLICK);
            W.help_page = (W.help_page + 1) % 3;
        }
        break;

    case MODE_CLEAR:
        wd_sfx(SFX_WARP);
        if (W.beacons[W.cur_bcn].kind == BCN_BOSS && W.sector + 1 < MAX_SECTORS) {
            sector_generate(W.sector + 1);
            wd_banner(sector_name(W.sector), "NEW SECTOR CHARTED!", P_GOLD, 2.2f);
        }
        W.mode = MODE_SECTOR;
        W.mode_t = 0.0f;
        wd_set_bgm(BGM_SPACE);
        break;

    case MODE_GAMEOVER:
    case MODE_VICTORY:
        if (W.mode_t > 0.45f) {
            wd_sfx(SFX_UI_CLICK);
            W.mode = MODE_TITLE;
            W.mode_t = 0.0f;
            wd_set_bgm(BGM_TITLE);
        }
        break;

    default:
        break;
    }
}

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    gfx_init_palette();
    W.rng = 0x57525031u;
    W.mode = MODE_TITLE;
    W.gyro_ctrl = true; /* Default to QMI8658 Gyro/Tilt flight on watch! */
    W.gyro_need_zero = true;
    save_load();
    ship_init_craft(&W.p[0], (uint8_t)W.ui_ship, true);
    sector_generate(0);
    wd_set_bgm(BGM_TITLE);
}

void game_post(const game_ev_t *ev)
{
    if (!ev) return;

    switch (ev->type) {
    case EV_TOUCH_DOWN:
        W.touch = true;
        W.tx0 = W.tx = ev->x;
        W.ty0 = W.ty = ev->y;
        if (W.mode == MODE_PLAY) {
            /* Lower-left button: 1-tap FTL Reactor Shift (WEP / SHD / ENG) */
            if (ev->x < 75.0f && ev->y >= 112.0f) {
                play_cycle_reactor();
            /* Lower-right button: Star Control Ship Special! */
            } else if (ev->x >= 80.0f && ev->y >= 112.0f) {
                play_fire_special(0);
            } else {
                /* Tap anywhere in open space to fire; in DRAG mode dragging steers! */
                W.fire_tap = true;
                W.fire_hold = true;
                W.stick_active = !W.gyro_ctrl;
            }
        } else {
            handle_tap(ev->x, ev->y);
        }
        break;

    case EV_TOUCH_MOVE:
        W.tx = ev->x;
        W.ty = ev->y;
        break;

    case EV_TOUCH_UP:
        W.touch = false;
        W.fire_hold = false;
        W.stick_active = false;
        break;

    case EV_BOOT_DOWN:
        if (W.mode == MODE_PLAY) {
            play_fire_special(0);
        } else if (W.mode == MODE_TITLE) {
            W.mode = MODE_SHIP;
            W.mode_t = 0.0f;
            wd_sfx(SFX_UI_CLICK);
        } else if (W.mode == MODE_SHIP) {
            play_start_campaign((uint8_t)W.ui_ship);
        } else if (W.mode == MODE_SECTOR && W.sel_bcn >= 0 && sector_can_jump(W.cur_bcn, W.sel_bcn)) {
            sector_enter_beacon(W.sel_bcn);
        } else if (W.mode == MODE_CLEAR) {
            handle_tap(77.0f, 77.0f);
        }
        break;

    case EV_PWR_TAP:
        if (W.mode == MODE_PLAY || W.mode == MODE_SECTOR || W.mode == MODE_SHOP) {
            W.prev_mode = W.mode;
            W.mode = MODE_MENU;
            W.mode_t = 0.0f;
            W.banner_t = 0.0f;
            wd_sfx(SFX_UI_CLICK);
        } else if (W.mode == MODE_MENU || W.mode == MODE_HELP || W.mode == MODE_MP) {
            W.mode = (W.mode == MODE_MP && !W.in_run) ? MODE_TITLE : W.prev_mode;
            W.mode_t = 0.0f;
            if (W.mode == MODE_PLAY) W.gyro_need_zero = true;
            wd_sfx(SFX_UI_BACK);
        } else if (W.mode == MODE_SHIP) {
            W.mode = MODE_TITLE;
            W.mode_t = 0.0f;
            wd_sfx(SFX_UI_BACK);
        }
        break;

    case EV_PWR_HOLD:
        if (W.in_run || W.dirty_save) game_save_now();
        plat_power_off();
        break;

    case EV_KEY_DIR:
        W.key_dx = ev->a;
        W.key_dy = ev->b;
        break;

    case EV_CMD_START:
        W.ui_ship = (ev->a >= 0 && ev->a < SHIP_COUNT) ? ev->a : SHIP_VANGUARD;
        if (ev->b == 1) play_start_duel((uint8_t)W.ui_ship);
        else            play_start_campaign((uint8_t)W.ui_ship);
        break;

    case EV_CMD_MP:
        if (ev->a == 0) mp_stop();
        else            mp_start(ev->a);
        break;

    case EV_CMD_FIRE:
        if (W.mode == MODE_PLAY) play_fire_primary(0);
        break;

    case EV_CMD_SPEC:
        if (W.mode == MODE_PLAY) play_fire_special(0);
        break;

    case EV_CMD_REACTOR:
        if (W.mode == MODE_PLAY) play_cycle_reactor();
        break;

    case EV_CMD_JUMP:
        if (W.mode == MODE_SECTOR && ev->a >= 0 && ev->a < MAX_BEACONS) {
            sector_enter_beacon(ev->a);
        }
        break;

    default:
        break;
    }
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t ev = { .type = (uint8_t)type, .x = 0, .y = 0, .a = a, .b = b };
    game_post(&ev);
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    W.t = t;
    W.mode_t += dt;
    if (W.banner_t > 0.0f) W.banner_t -= dt;

    /* Update QMI8658 Gyro/Tilt flight vector */
    float mx = (float)W.key_dx;
    float my = (float)W.key_dy;

    if (W.gyro_ctrl && m && m->valid) {
        if (W.gyro_need_zero) {
            W.gx0 = m->gx;
            W.gy0 = m->gy;
            W.gyro_need_zero = false;
        }
        float dx = m->gx - W.gx0;
        float dy = m->gy - W.gy0;
        float mag = sqrtf(dx * dx + dy * dy);
        if (mag > 0.07f) {
            float norm = (mag - 0.07f) / 0.23f;
            if (norm > 1.0f) norm = 1.0f;
            W.tilt_x = (dx / mag) * norm;
            W.tilt_y = (dy / mag) * norm;
        } else {
            W.tilt_x = 0.0f;
            W.tilt_y = 0.0f;
        }
        if (mx == 0.0f && my == 0.0f) {
            mx = W.tilt_x;
            my = W.tilt_y;
        }
    }

    /* Optional touch drag steering when GYRO is toggled OFF */
    if (!W.gyro_ctrl && W.stick_active && W.touch) {
        float dx = W.tx - W.tx0;
        float dy = W.ty - W.ty0;
        float d  = sqrtf(dx * dx + dy * dy);
        if (d > 5.0f) {
            float norm = d / 26.0f;
            if (norm > 1.0f) norm = 1.0f;
            mx = (dx / d) * norm;
            my = (dy / d) * norm;
        }
    }

    W.move_x = mx;
    W.move_y = my;

    mp_tick(dt);

    if (W.mode == MODE_PLAY) {
        play_tick(dt);
    }

    if (W.dirty_save) {
        W.save_cd -= dt;
        if (W.save_cd <= 0.0f) game_save_now();
    }
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }
int  game_frame_ms(void) { return 16; }
uint8_t game_brightness(void) { return (W.mode == MODE_DARK) ? 0 : 255; }

void game_status(char *buf, int n)
{
    const char *mnames[] = {
        "TITLE", "SHIP", "SECTOR", "SHOP", "PLAY", "MENU", "HELP",
        "MP", "CLEAR", "GAMEOVER", "VICTORY", "DARK"
    };
    const char *mn = (W.mode < (sizeof(mnames) / sizeof(mnames[0]))) ? mnames[W.mode] : "?";
    snprintf(buf, (size_t)n,
             "mode=%s ship=%s sec=%d bcn=%d hull=%d/%d shd=%d/%d scrap=%d pwr=%d mp=%d duel=%d",
             mn, ship_spec(W.p[0].ship)->name, W.sector + 1, W.cur_bcn,
             W.p[0].hull, W.p[0].max_hull, W.p[0].shields, W.p[0].max_shields,
             W.scrap, W.p[0].pwr, W.mp_active ? 1 : 0, W.duel_mode ? 1 : 0);
}

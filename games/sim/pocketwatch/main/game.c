// POCKET WATCH — Core State Machine, 6-Axis Gyroscope 3D Tilt, Horology Kinematics & Watchmaker Deck.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265358979323846f

pw_state_t W;
uint16_t pw_xa[LH], pw_xb[LH];

#define QLEN 32
static game_ev_t s_q[QLEN];
static volatile int s_qh, s_qt;

static const uint8_t BRIGHT_TABLE[5] = {26, 72, 128, 192, 255};
static const char *const BRIGHT_NAME[5] = {"NIGHT 10%", "DIM 28%", "MED 50%", "HIGH 75%", "MAX 100%"};
static const double  SPEED_MULT[4]   = {1.0, 60.0, 1800.0, 43200.0}; /* REAL, 1m/s, 30m/s, 12h/s (1 day/2s) */

/* Sane modern fallback UTC epoch (2026-12-20 18:10:00 PST = 2026-12-21 02:10:00 UTC) if RTC/NVS unset */
#define DEFAULT_UTC_EPOCH 1797819000LL

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float wrap_pi(float a)
{
    while (a >  PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}

static void init_chords(void)
{
    float r2 = (float)VIEW_R * (float)VIEW_R;
    for (int y = 0; y < LH; y++) {
        float dy = (float)y + 0.5f - (float)VIEW_CY;
        float rem = r2 - dy * dy;
        if (rem <= 0.0f) {
            pw_xa[y] = LW;
            pw_xb[y] = 0;
        } else {
            float dx = sqrtf(rem);
            int a = (int)floorf((float)VIEW_CX - dx);
            int b = (int)ceilf((float)VIEW_CX + dx);
            if (a < 0) a = 0;
            if (b > LW) b = LW;
            pw_xa[y] = (uint16_t)a;
            pw_xb[y] = (uint16_t)b;
        }
    }
}

void pw_save_now(void)
{
    W.save.magic   = SAVE_MAGIC;
    W.save.version = SAVE_VERSION;
    W.save.saved_utc_sec = (int64_t)floor(W.base_utc_sec + (double)(W.t - W.base_mono_t));
    plat_save(&W.save, sizeof(W.save));
}

void pw_toast(const char *msg, float secs)
{
    snprintf(W.toast, sizeof(W.toast), "%.43s", msg ? msg : "");
    W.toast_t = secs;
}

const char *game_finish_name(watch_finish_t fin)
{
    static const char *const N[FINISH_COUNT] = {
        "GENEVA BLUE", "SAVOY IVORY", "GLASHUTTE", "NOIR CHRONO", "RETRO 1978", "ROMA ANTIQUA"
    };
    return N[(int)fin % FINISH_COUNT];
}

const char *game_speed_name(int spd_idx)
{
    static const char *const S[4] = {"REAL", "60X", "1800X", "1D/2S"};
    return S[spd_idx & 3];
}

void game_set_utc_epoch(int64_t utc_sec, bool synced_atomic)
{
    W.base_utc_sec   = (double)utc_sec;
    W.base_mono_t    = W.t;
    W.sim_offset_sec = 0.0;
    W.live_utc_sec   = W.base_utc_sec;
    if (synced_atomic) W.atomic_synced = true;
    plat_set_wall_epoch_us(utc_sec * 1000000LL);
    astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
    pw_save_now();
}

void game_set_tz_min(int tz_min)
{
    if (tz_min < -720) tz_min = -720;
    if (tz_min >  840) tz_min =  840;
    W.save.tz_offset_min = (int16_t)tz_min;
    astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
    pw_save_now();
}

void game_set_tide_off_min(int tide_min)
{
    if (tide_min < -360) tide_min = -360;
    if (tide_min >  360) tide_min =  360;
    W.save.tide_offset_min = (int16_t)tide_min;
    astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
    pw_save_now();
}

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    init_chords();

    pw_save_t loaded = {0};
    if (plat_load(&loaded, sizeof(loaded)) == sizeof(loaded) &&
        loaded.magic == SAVE_MAGIC && loaded.version == SAVE_VERSION) {
        W.save = loaded;
        if (W.save.finish >= FINISH_COUNT) W.save.finish = FINISH_GOLD;
        if (W.save.bright_lvl > 4) W.save.bright_lvl = 4;
        if (W.save.sfx_mode > 2)   W.save.sfx_mode = 1;
        if (W.save.tz_offset_min < -720 || W.save.tz_offset_min > 840) W.save.tz_offset_min = -480;
        if (W.save.tide_offset_min < -360 || W.save.tide_offset_min > 360) W.save.tide_offset_min = 0;
        W.save.wifi_sync_req = 0;
    } else {
        W.save.magic           = SAVE_MAGIC;
        W.save.version         = SAVE_VERSION;
        W.save.finish          = FINISH_GOLD;
        W.save.bright_lvl      = 4;
        W.save.sfx_mode        = 0; /* Silent mechanical timepiece */
        W.save.hud_mode        = 0; /* Pure uncluttered full-circle watch on start */
        W.save.tz_offset_min   = -480; /* PST (UTC-8) default */
        W.save.tide_offset_min = 0;
        W.save.saved_utc_sec   = DEFAULT_UTC_EPOCH;
    }

    r3d_init();

    /* Initialize live wall clock: prefer hardware RTC / SNTP atomic time -> else NVS epoch -> default */
    int64_t wall_us = plat_wall_epoch_us();
    W.atomic_synced = plat_wifi_time_synced();
    if (wall_us > 1700000000LL * 1000000LL) {
        W.base_utc_sec = (double)wall_us * 1e-6;
    } else if (W.save.saved_utc_sec > 1700000000LL) {
        W.base_utc_sec = (double)W.save.saved_utc_sec;
        plat_set_wall_epoch_us(W.save.saved_utc_sec * 1000000LL);
    } else {
        W.base_utc_sec = (double)DEFAULT_UTC_EPOCH;
        plat_set_wall_epoch_us(DEFAULT_UTC_EPOCH * 1000000LL);
    }
    W.live_utc_sec = W.base_utc_sec;
    astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
    plat_battery_read(&W.bat);
    W.bat_timer = 0.0f;

    /* Start clean with zero center occlusion */
    W.yaw = 0.0f;
    W.pitch = 0.0f;
    W.target_yaw = 0.0f;
    W.last_tap_t = -10.0f;
    pw_save_now();
}

void game_post(const game_ev_t *e)
{
    int nxt = (s_qt + 1) % QLEN;
    if (nxt != s_qh) {
        s_q[s_qt] = *e;
        s_qt = nxt;
    }
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static void adjust_clock_field(int delta)
{
    int y = W.astro.year, m = W.astro.month, d = W.astro.day;
    int hr = W.astro.hour, mn = W.astro.minute, sc = W.astro.second;

    switch (W.set_field) {
    case 0: hr = (hr + delta + 24) % 24; break;
    case 1: mn = (mn + delta + 60) % 60; sc = 0; break;
    case 2: {
        int dim = astro_days_in_month(y, m);
        d += delta;
        if (d < 1) d = dim;
        if (d > dim) d = 1;
        break;
    }
    case 3:
        m += delta;
        if (m < 1) m = 12;
        if (m > 12) m = 1;
        if (d > astro_days_in_month(y, m)) d = astro_days_in_month(y, m);
        break;
    case 4:
        y += delta;
        if (y < 2000) y = 2000;
        if (y > 2099) y = 2099;
        if (d > astro_days_in_month(y, m)) d = astro_days_in_month(y, m);
        break;
    case 5: {
        int tz = W.save.tz_offset_min + delta * 30;
        if (tz < -720) tz = 840;
        if (tz >  840) tz = -720;
        W.save.tz_offset_min = (int16_t)tz;
        astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
        pw_save_now();
        return;
    }
    case 6: {
        int td = W.save.tide_offset_min + delta * 15;
        if (td < -360) td = 360;
        if (td >  360) td = -360;
        W.save.tide_offset_min = (int16_t)td;
        astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);
        pw_save_now();
        return;
    }
    default: break;
    }
    int64_t new_utc = astro_make_utc_epoch(y, m, d, hr, mn, sc, W.save.tz_offset_min);
    game_set_utc_epoch(new_utc, false);
}

static void handle_deck_tap(float x, float y)
{
    if (y >= 98 && y <= 152) {
        W.save.finish = (uint8_t)((W.save.finish + 1) % FINISH_COUNT);
        W.flash_t = 1.0f;
        pw_save_now();
    } else if (y >= 154 && y <= 208) {
        if (x < VIEW_CX) {
            W.speed_idx = (W.speed_idx + 1) & 3;
            if (W.speed_idx == 0) W.sim_offset_sec = 0.0;
        } else {
            W.caseback = !W.caseback;
            W.drag_yaw = 0.0f;
            W.drag_pitch = 0.0f;
            W.flash_t = 0.85f;
        }
    } else if (y >= 210 && y <= 264) {
        W.speed_idx = 0;
        W.sim_offset_sec = 0.0;
        W.ui = UI_SETCLOCK;
        W.set_field = 0;
    } else if (y >= 266 && y <= 320) {
        /* Dedicated full-width AMOLED Brightness Bar: [-] left | cycle middle | [+] right! */
        int lvl = (int)W.save.bright_lvl;
        if (x < 142) {
            if (lvl > 0) lvl--;
        } else if (x > 322) {
            if (lvl < 4) lvl++;
        } else {
            lvl = (lvl + 1) % 5;
        }
        W.save.bright_lvl = (uint8_t)lvl;
        pw_save_now();
    } else if (y >= 322 && y <= 378) {
        if (x < VIEW_CX) {
            pw_save_now();
            plat_return_to_library();
        } else {
            W.ui = UI_WATCH;
        }
    }
}

static void handle_setclock_tap(float x, float y)
{
    if (y >= 130 && y <= 180) {
        int col = (int)((x - 64.0f) / 86.0f);
        if (col >= 0 && col < 4) W.set_field = col;
    } else if (y >= 182 && y <= 232) {
        int col = (int)((x - 104.0f) / 88.0f);
        if (col >= 0 && col < 3) W.set_field = 4 + col;
    } else if (y >= 238 && y <= 304) {
        if (x < 210) adjust_clock_field(-1);
        else if (x > 254) adjust_clock_field(+1);
    } else if (y >= 308 && y <= 370) {
        if (x < VIEW_CX) {
            W.save.wifi_sync_req = 1;
            pw_save_now();
            pw_toast("SYNCING VIA WIFI...", 2.0f);
            plat_request_wifi_resync();
        } else {
            W.ui = UI_WATCH;
            pw_save_now();
            pw_toast("CLOCK SAVED", 1.4f);
        }
    }
}

static void chrono_toggle(void)
{
    W.column_target += PI_F * 0.25f; /* Advance 8-pillar blued steel Column Wheel by 45 deg! */
    if (!W.chrono_active || !W.chrono_running) {
        W.chrono_active  = true;
        W.chrono_running = true;
        W.flyback_anim   = false;
        pw_toast("CHRONO START", 1.2f);
    } else {
        W.chrono_running = false;
        char msg[36];
        int m = (int)(W.chrono_sec / 60.0f) % 60;
        float s = fmodf(W.chrono_sec, 60.0f);
        snprintf(msg, sizeof(msg), "SPLIT %02d:%04.1f", m, s);
        pw_toast(msg, 1.8f);
    }
}

static void chrono_reset(void)
{
    if (!W.chrono_active && W.chrono_sec < 0.01f) return;
    W.column_target += PI_F * 0.25f;
    W.chrono_running = false;
    W.flyback_anim   = true;
    pw_toast("CHRONO FLYBACK", 1.2f);
}

static void handle_watch_tap(float x, float y)
{
    /* Direct sub-dial touch pushers on Chronograph Dial:
     *   3:00 (330, 244) = Chronograph Start / Stop pusher!
     *   9:00 (134, 244) = Chronograph Flyback Reset (when stopwatch active)! */
    if (!W.caseback) {
        if (hypotf(x - 330.0f, y - 244.0f) < 56.0f) {
            chrono_toggle();
            return;
        }
        if (W.chrono_active && hypotf(x - 134.0f, y - 244.0f) < 56.0f) {
            chrono_reset();
            return;
        }
    }

    if (W.t - W.last_tap_t < 0.38f) {
        /* Double-Tap -> Flip cleanly between Chronograph Dial & Exhibition Sapphire Caseback! */
        W.save.hud_mode ^= 1; /* Revert single-tap HUD flip from first tap */
        W.caseback = !W.caseback;
        W.drag_yaw = 0.0f;
        W.drag_pitch = 0.0f;
        W.force_tilt = false;
        W.flash_t = 0.85f;
        W.last_tap_t = -10.0f;
        pw_save_now();
        pw_toast(W.caseback ? "EXHIBITION CASEBACK" : "CHRONOGRAPH DIAL", 1.5f);
    } else {
        /* Single-Tap -> Toggle clean luxury dial vs astronomical telemetry pills */
        W.save.hud_mode ^= 1;
        pw_save_now();
        W.last_tap_t = W.t;
    }
}

static void drain_events(void)
{
    while (s_qh != s_qt) {
        game_ev_t e = s_q[s_qh];
        s_qh = (s_qh + 1) % QLEN;
        switch (e.type) {
        case EV_TOUCH_DOWN:
            W.touch_down    = true;
            W.touch_dragged = false;
            W.tx0 = W.tx = e.x;
            W.ty0 = W.ty = e.y;
            W.touch_down_t = W.t;
            break;
        case EV_TOUCH_MOVE: {
            float dx = e.x - W.tx, dy = e.y - W.ty;
            W.tx = e.x; W.ty = e.y;
            if (fabsf(W.tx - W.tx0) > 10.0f || fabsf(W.ty - W.ty0) > 10.0f) W.touch_dragged = true;
            if (W.ui == UI_WATCH && W.touch_dragged) {
                W.force_tilt = false;
                /* Touch-drag peeks deep inside the flat circular movement! */
                W.drag_yaw   = clampf(W.drag_yaw + dx * 0.0075f, -0.82f, 0.82f);
                W.drag_pitch = clampf(W.drag_pitch + dy * 0.0075f, -0.82f, 0.82f);
                W.vyaw       = clampf(dx * 0.07f, -2.5f, 2.5f);
                W.vpitch     = clampf(dy * 0.07f, -2.5f, 2.5f);
            }
            break;
        }
        case EV_TOUCH_UP: {
            bool dragged = W.touch_dragged;
            W.touch_down = false;
            W.touch_dragged = false;
            if (W.ui == UI_DECK) {
                if (!dragged) handle_deck_tap(e.x, e.y);
            } else if (W.ui == UI_SETCLOCK) {
                if (!dragged) handle_setclock_tap(e.x, e.y);
            } else if (!dragged) {
                handle_watch_tap(e.x, e.y);
            }
            break;
        }
        case EV_BOOT_UP:
            if (W.ui == UI_WATCH) {
                /* Quick 1-click AMOLED brightness dimming right from the watch face (BOOT button)! */
                W.save.bright_lvl = (uint8_t)((W.save.bright_lvl + 4) % 5); /* Step down: MAX -> HIGH -> MED -> DIM -> NIGHT -> MAX */
                pw_save_now();
                char msg[36];
                snprintf(msg, sizeof(msg), "BRIGHT: %s", BRIGHT_NAME[W.save.bright_lvl % 5]);
                pw_toast(msg, 1.4f);
            } else if (W.ui == UI_SETCLOCK) {
                adjust_clock_field(+1);
            } else {
                W.save.bright_lvl = (uint8_t)((W.save.bright_lvl + 1) % 5);
                pw_save_now();
            }
            break;
        case EV_PWR_TAP:
            if (W.ui == UI_WATCH) {
                W.ui = UI_DECK;
            } else if (W.ui == UI_SETCLOCK) {
                W.ui = UI_DECK;
                pw_save_now();
            } else {
                W.ui = UI_WATCH;
            }
            break;
        case EV_PWR_HOLD:
            pw_save_now();
            plat_power_off();
            break;
        case EV_SET_FINISH:
            W.save.finish = (uint8_t)(e.a % FINISH_COUNT);
            W.flash_t = 0.8f;
            pw_save_now();
            break;
        case EV_SET_SPEED:
            W.speed_idx = e.a & 3;
            if (W.speed_idx == 0) W.sim_offset_sec = 0.0;
            break;
        case EV_SET_VIEW:
            W.caseback = (e.a != 0);
            W.drag_yaw = 0.0f;
            W.drag_pitch = 0.0f;
            W.flash_t = 0.6f;
            break;
        case EV_SET_TILT:
            W.force_tilt  = true;
            W.force_yaw   = clampf(e.x * (PI_F / 180.0f), -0.88f, 0.88f);
            W.force_pitch = clampf(e.y * (PI_F / 180.0f), -0.88f, 0.88f);
            W.yaw         = W.force_yaw;
            W.pitch       = W.force_pitch;
            break;
        case EV_SET_BRIGHT:
            W.save.bright_lvl = (uint8_t)(e.a < 0 ? 0 : (e.a > 4 ? 4 : e.a));
            pw_save_now();
            break;
        case EV_CHRONO:
            if (e.a == 0) chrono_toggle();
            else          chrono_reset();
            break;
        default: break;
        }
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    W.t = t;
    if (m) W.mot = *m;
    drain_events();

    /* 1. Advance Astronomical Clock (live real time OR synchronized fast-forward showcase!) */
    double real_utc = W.base_utc_sec + (double)(W.t - W.base_mono_t);
    if (W.speed_idx > 0) {
        W.sim_offset_sec += (double)dt * (SPEED_MULT[W.speed_idx] - 1.0);
    }
    W.live_utc_sec = real_utc + W.sim_offset_sec;
    astro_compute(W.live_utc_sec, W.save.tz_offset_min, W.save.tide_offset_min, &W.astro);

    /* Periodic NVS epoch checkpoint every 60 s + non-blocking AXP2101 battery poll every 3 s */
    W.save_timer += dt;
    if (W.save_timer >= 60.0f) {
        W.save_timer = 0.0f;
        pw_save_now();
    }
    W.bat_timer += dt;
    if (W.bat_timer >= 3.0f) {
        W.bat_timer = 0.0f;
        plat_battery_read(&W.bat);
    }

    /* 2. 6-Axis QMI8658 Gyroscope + Touch Drag Flat-Window Parallax & Pendulum Rotor Physics (100% silent!) */
    float sim_gx = 0.0f, sim_gy = 0.0f;
    if (W.force_tilt) {
        W.yaw   = W.force_yaw;
        W.pitch = W.force_pitch;
        sim_gx  = sinf(W.force_yaw);
        sim_gy  = sinf(W.force_pitch);
    } else {
        if (W.mot.valid) {
            /* Zero-lag fusion of gravity vector + live QMI8658 gyro rates (wx, wy) for deep 3D parallax! */
            float want_gy = clampf(W.mot.gx * 1.28f + W.mot.wx * 0.16f, -0.88f, 0.88f);
            float want_gp = clampf(W.mot.gy * 1.24f + W.mot.wy * 0.16f, -0.86f, 0.86f);
            float k = fminf(1.0f, dt * 16.0f);
            W.gyro_yaw   += (want_gy - W.gyro_yaw) * k;
            W.gyro_pitch += (want_gp - W.gyro_pitch) * k;
            sim_gx = W.mot.gx;
            sim_gy = W.mot.gy;
        } else {
            W.gyro_yaw   *= expf(-dt * 4.0f);
            W.gyro_pitch *= expf(-dt * 4.0f);
        }

        if (!W.touch_down) {
            W.drag_yaw    = clampf(W.drag_yaw + W.vyaw * dt, -0.84f, 0.84f);
            W.drag_pitch  = clampf(W.drag_pitch + W.vpitch * dt, -0.84f, 0.84f);
            W.vyaw       *= expf(-dt * 4.5f);
            W.vpitch     *= expf(-dt * 4.5f);
            /* Gently spring touch-drag offset back to live gyro orientation */
            W.drag_yaw   *= expf(-dt * 2.4f);
            W.drag_pitch *= expf(-dt * 2.4f);
        }

        float want_yaw   = clampf(W.drag_yaw + W.gyro_yaw, -0.88f, 0.88f);
        float want_pitch = clampf(W.drag_pitch + W.gyro_pitch, -0.88f, 0.88f);
        float k_cam = fminf(1.0f, dt * 13.0f);
        W.yaw   += (want_yaw   - W.yaw)   * k_cam;
        W.pitch += (want_pitch - W.pitch) * k_cam;
    }

    /* 3. Real Rigid-Body Gravity & Gyroscope Physics for the 3D Automatic Winding Rotor!
     * Heavy peripheral arc swings freely under real gravity (gx, gy), reacts to wrist twists (wz),
     * and mechanically winds the 11:00 Automatic Reverser Pinion & 10:30 Mainspring Barrel! */
    {
        float g_planar = hypotf(sim_gx, sim_gy);
        float g_torque = 0.0f;
        if (g_planar > 0.03f) {
            float target_ang = atan2f(sim_gx, sim_gy); /* 0 = 6:00 bottom when upright! */
            float err = wrap_pi(target_ang - W.rotor_ang);
            g_torque = 28.0f * fminf(g_planar, 1.0f) * sinf(err);
        }
        float gyro_torque = W.mot.valid ? (-W.mot.wz * 8.5f + (W.mot.wx - W.mot.wy) * 1.8f) : 0.0f;
        /* Touch-drag & wrist-flick impulse also spins the automatic rotor smoothly! */
        float drag_impulse = (W.vyaw - W.vpitch) * 3.0f;
        if (W.mot.valid && W.mot.shake > 0.22f) {
            float dir = (W.rotor_vel >= 0.0f) ? 1.0f : -1.0f;
            W.rotor_vel += dir * (W.mot.shake - 0.22f) * 16.0f * dt;
        }
        W.rotor_vel += (g_torque + gyro_torque + drag_impulse - W.rotor_vel * 1.85f) * dt;
        W.rotor_vel  = clampf(W.rotor_vel, -18.0f, 18.0f);
        float d_rot  = W.rotor_vel * dt;
        W.rotor_ang  = wrap_pi(W.rotor_ang + d_rot);
        W.rotor_wind_acc += fabsf(d_rot) * 1.85f;
        if (W.rotor_wind_acc > 6283.0f) W.rotor_wind_acc -= 6283.0f;
    }

    /* 4. Mechanical Chronograph Stopwatch, Heart-Cam Flyback Reset & 8-Pillar Column Wheel */
    if (W.chrono_running) {
        W.chrono_sec += dt;
        if (W.chrono_sec >= 1800.0f) W.chrono_sec -= 1800.0f;
    } else if (W.flyback_anim) {
        W.chrono_sec *= expf(-dt * 14.0f);
        if (W.chrono_sec < 0.05f) {
            W.chrono_sec    = 0.0f;
            W.chrono_active = false;
            W.flyback_anim  = false;
        }
    }
    W.column_ang += (W.column_target - W.column_ang) * fminf(1.0f, dt * 16.0f);

    if (W.flash_t > 0.0f) W.flash_t = fmaxf(0.0f, W.flash_t - dt * 2.6f);
    if (W.toast_t > 0.0f) W.toast_t = fmaxf(0.0f, W.toast_t - dt);
}

void game_frame_begin(void)
{
    /* Compute exact mechanical angles from live astronomical state! */
    double sec_f = (double)W.astro.second + W.astro.sub_sec;
    /* Authentic 8-beat/s mechanical high-beat sweep on running seconds at 1x speed */
    double sec_mech = (W.speed_idx == 0) ? (floor(sec_f * 8.0) / 8.0) : sec_f;
    double min_f = (double)W.astro.minute + sec_f / 60.0;
    double hr_f  = (double)(W.astro.hour % 12) + min_f / 60.0;

    float ang_sec_live = (float)((sec_mech / 60.0) * 2.0 * PI_F);
    float ang_min      = (float)((min_f    / 60.0) * 2.0 * PI_F);
    float ang_hr       = (float)((hr_f     / 12.0) * 2.0 * PI_F);

    /* Central sweeping hand: authentic 1/5-second chronograph sweep when active, else live running seconds! */
    float chrono_step_s = W.flyback_anim ? W.chrono_sec : (floorf(W.chrono_sec * 5.0f) * 0.2f);
    float ang_sec_center = W.chrono_active
        ? (float)(fmodf(chrono_step_s, 60.0f) / 60.0f * 2.0f * PI_F)
        : ang_sec_live;
    float ang_chrono_min = (float)(fmodf(W.chrono_sec / 60.0f, 30.0f) / 30.0f * 2.0f * PI_F);

    /* 9:00 Tide hand (0.0=HIGH at 12:00, 0.25=EBB at 3:00, 0.50=LOW at 6:00, 0.75=FLOOD at 9:00) */
    float ang_tide = (float)(W.astro.tide_phase * 2.0 * PI_F);

    /* 12:00 Starry Moonphase Disc (rotates PI rad per synodic lunation -> twin moons alternate!) */
    float ang_moon = (float)(W.astro.moon_phase * PI_F);

    /* 6:00 Oscillating Balance Wheel (4 Hz = 8 beats/sec sinusoidal horological oscillation!) */
    float beat_t   = W.t * (W.speed_idx > 0 ? 1.8f : 1.0f);
    float ang_bal  = 1.28f * sinf(beat_t * 2.0f * PI_F * 2.0f); /* 2 full cycles/sec = 4 impulses/sec */
    float ang_pal  = 0.22f * ((sinf(beat_t * 2.0f * PI_F * 2.0f) >= 0.0f) ? 1.0f : -1.0f);

    /* Calibrated Real-Measurement Gear Train (EVERY SINGLE GEAR MEASURES A TRUE HOROLOGICAL QUANTITY!):
     *   - 6:00 15T Escape Wheel:  4 beats/sec -> 1 rev = exact 7.50 s (measures escapement impulses!)
     *   - 6:00 26T Steel Left:    meshes 15:26 w/ Escape -> 1 rev = exact 13.00 s
     *   - 6:00 32T Gold Right:    meshes 26:32 w/ 26T    -> 1 rev = exact 16.00 s
     *   - 9:00 30T Steel:         1 rev = exact 60.00 s (directly drives live Running Seconds!)
     *   - Center 40T Gold Great:  meshes 30:40 w/ 9:00   -> 1 rev = exact 80.00 s (+ chrono clutch!)
     *   - Center 24T Steel:       1 rev = exact 30.00 s (measures exact 30-second half-minutes!)
     *   - 3:00 30T Gold Chrono:   1 rev = 60.00 s idle, kicks to 1 rev = exact 6.00 s (0.1 min!) when Chrono runs!
     *   - 8:00 28T Steel Reserve: meshes 30:28 w/ 9:00 + live AXP2101 Battery Power-Reserve indicator!
     *   - 4:30 31T Rose Calendar: 31 teeth (1/day), meshes 30:31 w/ 3:00 + live Day-of-Month progress! */
    float esc_steps = floorf(beat_t * 4.0f) + clampf((beat_t * 4.0f - floorf(beat_t * 4.0f)) * 4.0f, 0.0f, 1.0f);
    float ang_esc   = -esc_steps * (2.0f * PI_F / 30.0f) - (W.speed_idx > 0 ? ang_sec_live * 4.0f : 0.0f);
    float g_third   = -ang_esc * (15.0f / 26.0f);                             /* 6:00 26T Left: 1 rev / 13.0s */
    float g_fourth  = -g_third * (26.0f / 32.0f);                             /* 6:00 32T Right: 1 rev / 16.0s */
    float chrono_boost = W.chrono_running ? ((W.chrono_sec / 6.0f) * 2.0f * PI_F * 0.25f) : 0.0f;
    float g_center  = -ang_sec_live * (30.0f / 40.0f) - chrono_boost;         /* Center 40T Great: exact 30:40 mesh! */
    float g_barrel  = -g_center * (40.0f / 36.0f) + W.rotor_wind_acc * 0.45f; /* Caseback 36T Barrel: gyro-wound! */

    /* Map smoothed QMI8658 gyroscope + touch tilt into [-1..+1] for sheen, facets & cavity parallax! */
    float tilt_x = clampf(sinf(W.yaw)   * 1.20f, -1.0f, 1.0f);
    float tilt_y = clampf(sinf(W.pitch) * 1.20f, -1.0f, 1.0f);

    r3d_watch_pose_t pose = {
        .tilt_x          = tilt_x,
        .tilt_y          = tilt_y,
        .caseback        = W.caseback,
        .flash_boost     = W.flash_t * W.flash_t * 0.72f,
        .ang_hr          = ang_hr,
        .ang_min         = ang_min,
        .ang_sec_live    = ang_sec_live,
        .ang_sec_center  = ang_sec_center,
        .ang_chrono_min  = ang_chrono_min,
        .ang_tide        = ang_tide,
        .ang_moon_disc   = ang_moon,
        .ang_balance     = ang_bal,
        .ang_escape      = ang_esc,
        .ang_pallet      = ang_pal,
        .ang_gear_fourth = g_fourth,
        .ang_gear_third  = g_third,
        .ang_gear_barrel = g_barrel,
        .ang_gear_center = g_center,
        .ang_column      = W.column_ang,
        .ang_rotor       = W.rotor_ang,
        .rotor_wind_acc  = W.rotor_wind_acc,
        .chrono_active   = W.chrono_active,
        .chrono_running  = W.chrono_running,
        .chrono_sec      = W.chrono_sec,
        .finish          = W.save.finish,
        .day_num         = W.astro.day,
        .month_num       = W.astro.month,
        .wday_num        = W.astro.wday,
        .moon_illum_pct  = (int)round(W.astro.moon_illum_pct),
        .moon_phase      = (float)W.astro.moon_phase,
        .local_hour_f    = (float)W.astro.hour + (float)W.astro.minute / 60.0f + (float)W.astro.second / 3600.0f,
        .lst_deg         = (float)W.astro.lst_deg,
        .obs_lat_deg     = (float)W.astro.obs_lat_deg,
        .sun_alt_deg     = (float)W.astro.sun_alt_deg,
        .sun_az_deg      = (float)W.astro.sun_az_deg,
        .moon_alt_deg    = (float)W.astro.moon_alt_deg,
        .moon_az_deg     = (float)W.astro.moon_az_deg,
        .tide_pct        = (int)round(W.astro.tide_height_pct),
        .bat_pct         = W.bat.percent,
        .bat_mv          = W.bat.mv,
        .bat_valid       = W.bat.valid,
        .bat_present     = W.bat.present,
        .bat_usb         = W.bat.usb,
        .bat_charging    = W.bat.charging,
    };
    r3d_prepare_watch(&pose);
}

void game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    draw_watch_band(B, zbuf);
    draw_hud_and_menus_band(B);
}

int game_frame_ms(void) { return 33; }
uint8_t game_brightness(void) { return BRIGHT_TABLE[W.save.bright_lvl % 5]; }
void game_set_perf(float fps, float cpu_ms) { W.fps = fps; W.cpu_ms = cpu_ms; }

void game_status(char *buf, int n)
{
    char chbuf[40] = "", bbuf[44] = "";
    if (W.chrono_active) {
        int m = (int)(W.chrono_sec / 60.0f) % 60;
        float s = fmodf(W.chrono_sec, 60.0f);
        snprintf(chbuf, sizeof(chbuf), " | %s %02d:%04.1f", W.chrono_running ? "CHRONO" : "SPLIT", m, s);
    }
    if (W.bat.valid && W.bat.present && W.bat.percent >= 0) {
        snprintf(bbuf, sizeof(bbuf), " | Batt:%d%%%s(%dmV)",
                 W.bat.percent, W.bat.charging ? "+" : "", W.bat.mv);
    } else if (W.bat.valid && W.bat.usb) {
        snprintf(bbuf, sizeof(bbuf), " | Batt:USB");
    }
    snprintf(buf, (size_t)n,
             "PocketWatch %04d-%02d-%02d %02d:%02d:%02d TZ%+d | Moon:%s(%.0f%% d%.1f) | Tide:%s(%.0f%% %s)%s | %s %s%s | %.1ffps",
             W.astro.year, W.astro.month, W.astro.day, W.astro.hour, W.astro.minute, W.astro.second,
             (int)W.save.tz_offset_min,
             W.astro.moon_name, W.astro.moon_illum_pct, W.astro.moon_age_days,
             W.astro.tide_state, W.astro.tide_height_pct, W.astro.tide_spring_str,
             bbuf,
             game_finish_name((watch_finish_t)W.save.finish),
             W.caseback ? "BACK" : "DIAL", chbuf, W.fps);
}

// Retro Cartridge Library OS — portable state machine & touch/button controller.
#include "lib_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

lib_state_t L;

#define QLEN 24
static lib_ev_t s_q[QLEN];
static int s_qh, s_qt;

static void parse_semver(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s) return;
    while (*s == 'v' || *s == 'V' || *s == ' ') s++;
    int idx = 0;
    while (*s && idx < 3) {
        if (*s >= '0' && *s <= '9') v[idx] = v[idx] * 10 + (*s - '0');
        else if (*s == '.') idx++;
        else break;
        s++;
    }
}

int lib_cmp_ver(const char *a, const char *b)
{
    int va[3], vb[3];
    parse_semver(a, va);
    parse_semver(b, vb);
    for (int i = 0; i < 3; i++) {
        if (va[i] < vb[i]) return -1;
        if (va[i] > vb[i]) return 1;
    }
    return 0;
}

bool lib_is_installed(const lib_game_t *g)
{
    return g && L.slot.valid && !strcmp(g->id, L.slot.id);
}

bool lib_has_update(const lib_game_t *g)
{
    return lib_is_installed(g) && lib_cmp_ver(g->ver, L.slot.ver) > 0;
}

bool lib_has_save(int idx)
{
    if (idx < 0 || idx >= L.ngames || idx >= 16) return false;
    return (L.save_mask & (1u << idx)) != 0;
}

static void refresh_save_mask(void)
{
    uint16_t mask = 0;
    for (int i = 0; i < L.ngames && i < 16; i++) {
        if (plat_has_save(L.games[i].id)) mask |= (uint16_t)(1u << i);
    }
    L.save_mask = mask;
}

void lib_banner(const char *a, const char *b, float secs)
{
    snprintf(L.banner_a, sizeof(L.banner_a), "%.23s", a ? a : "");
    snprintf(L.banner_b, sizeof(L.banner_b), "%.23s", b ? b : "");
    L.banner_t = secs;
}

static void sfx(sfx_t s)
{
    if (L.sound > 0) plat_sfx(s);
}

static void seed_offline_slot_entry(void)
{
    if (L.ngames > 0 || !L.slot.valid) return;
    lib_game_t *g = &L.games[0];
    memset(g, 0, sizeof(*g));
    snprintf(g->id, sizeof(g->id), "%.23s", L.slot.id);
    snprintf(g->name, sizeof(g->name), "%.23s", L.slot.id);
    for (int i = 0; g->name[i]; i++) {
        if (g->name[i] >= 'a' && g->name[i] <= 'z') g->name[i] = (char)(g->name[i] - 32);
    }
    snprintf(g->genre, sizeof(g->genre), "IN SLOT");
    snprintf(g->ver, sizeof(g->ver), "%.15s", L.slot.ver);
    if (!strcmp(g->id, "monvale"))       { g->shell = 0; g->icon = 0; }
    else if (!strcmp(g->id, "minigp"))   { g->shell = 1; g->icon = 1; }
    else if (!strcmp(g->id, "ringroad")) { g->shell = 2; g->icon = 2; }
    else if (!strcmp(g->id, "lamplight")){ g->shell = 3; g->icon = 3; }
    else if (!strcmp(g->id, "chomp"))    { g->shell = 4; g->icon = 4; }
    else                                 { g->shell = 5; g->icon = 5; }
    snprintf(g->notes[0], sizeof(g->notes[0]), "OFFLINE CARTRIDGE");
    snprintf(g->notes[1], sizeof(g->notes[1]), "HOLD PWR FOR WIFI");
    g->note_n = 2;
    L.ngames = 1;
    L.cur = 0;
}

static void step_cart(int dir)
{
    if (L.ngames <= 1) return;
    int nxt = L.cur + dir;
    if (nxt < 0) nxt = 0;
    if (nxt >= L.ngames) nxt = L.ngames - 1;
    if (nxt != L.cur) {
        L.cur = nxt;
        L.note_page = 0;
        sfx(SFX_TICK);
    }
}

static void trigger_primary_action(void)
{
    if (L.ngames <= 0) {
        if (L.slot.valid) {
            sfx(SFX_INSERT);
            plat_net_play_slot();
        } else {
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
        }
        return;
    }
    const lib_game_t *g = &L.games[L.cur];
    bool inst = lib_is_installed(g);
    bool upd  = lib_has_update(g);

    if (inst && !upd) {
        sfx(SFX_INSERT);
        lib_banner("BOOTING", g->name, 2.0f);
        plat_net_play_slot();
        return;
    }

    if (L.net.wifi != WIFI_CONNECTED || !L.net.synced) {
        lib_banner("NEED WIFI", "HOLD PWR: SETUP", 1.8f);
        sfx(SFX_ERR);
        return;
    }

    L.mode = MODE_INSTALL;
    L.mode_t = 0;
    L.net.inst_st = INST_DOWNLOAD;
    L.net.inst_done = 0;
    L.net.inst_total = g->size;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "STARTING...");
    sfx(SFX_INSERT);
    plat_net_install(g);
}

static void handle_tap(float x, float y)
{
    if (L.mode == MODE_DARK) {
        L.mode = MODE_SHELF;
        L.mode_t = 0;
        return;
    }

    if (L.mode == MODE_SHELF) {
        if (L.ngames <= 0 || y < 24) {
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
            return;
        }
        /* Tap left peeking cartridge -> smoothly scroll & center it */
        if (x < 38 && L.cur > 0) { step_cart(-1); return; }
        /* Tap right peeking cartridge -> smoothly scroll & center it */
        if (x > 117 && L.cur + 1 < L.ngames) { step_cart(1); return; }
        /* Tap centered cartridge -> open Install/Overwrite & Save Data confirmation! */
        refresh_save_mask();
        L.mode = MODE_CONFIRM;
        L.mode_t = 0;
        L.note_page = 0;
        sfx(SFX_OK);
        return;
    }

    if (L.mode == MODE_CONFIRM) {
        if (L.ngames <= 0) { L.mode = MODE_SHELF; return; }
        const lib_game_t *g = &L.games[L.cur];
        bool saved = lib_has_save(L.cur);
        if (saved) {
            /* 4 rows: y=46..63 (KEEP SAVE / CONTINUE), y=66..83 (DELETE SAVE), y=86..103 (WHAT'S NEW), y=106..125 (CANCEL/BACK) */
            if (y >= 44 && y < 65) {
                trigger_primary_action(); /* Keeps existing save data! */
            } else if (y >= 65 && y < 85) {
                plat_wipe_save(g->id);
                L.save_mask &= (uint16_t)~(1u << L.cur);
                trigger_primary_action(); /* Starts fresh after deleting old save! */
            } else if (y >= 85 && y < 105) {
                L.mode = MODE_INFO;
                L.mode_t = 0;
                L.note_page = 0;
                sfx(SFX_OK);
            } else if (y >= 105) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        } else {
            /* 3 rows: y=52..71 (PLAY / INSTALL / UPDATE!), y=75..94 (WHAT'S NEW), y=98..119 (CANCEL/BACK) */
            if (y >= 50 && y < 73) {
                trigger_primary_action();
            } else if (y >= 73 && y < 96) {
                L.mode = MODE_INFO;
                L.mode_t = 0;
                L.note_page = 0;
                sfx(SFX_OK);
            } else if (y >= 96) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    if (L.mode == MODE_INFO) {
        /* Bottom buttons: Left = CONTINUE/INSTALL/UPDATE, Right = BACK to confirm */
        if (y >= 112 && y <= 140) {
            if (x < 82) {
                /* If game has save data, return to CONFIRM so user explicitly picks Keep vs Delete;
                 * otherwise run primary action directly! */
                if (lib_has_save(L.cur)) {
                    L.mode = MODE_CONFIRM;
                    L.mode_t = 0;
                    sfx(SFX_OK);
                } else {
                    trigger_primary_action();
                }
            } else {
                L.mode = MODE_CONFIRM;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
            return;
        }
        if (L.ngames > 0 && L.games[L.cur].note_n > 4 && y >= 50 && y <= 108) {
            L.note_page ^= 1;
            sfx(SFX_TICK);
        }
        return;
    }

    if (L.mode == MODE_INSTALL) {
        if (L.net.inst_st == INST_ERROR && y >= 106) {
            if (x < 77 && L.ngames > 0) {
                trigger_primary_action();
            } else {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                L.net.inst_st = INST_IDLE;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    if (L.mode == MODE_WIFI) {
        /* 4 clear rows: y=46..63 (JOIN WIFI / IP), y=66..83 (SYNC CATALOG),
         * y=86..103 (VERCEL CLOUD / FIND LAN IP), y=108..125 (BACK) */
        if (y >= 44 && y < 65) {
            L.mode = MODE_AP_SETUP;
            L.mode_t = 0;
            sfx(SFX_OK);
            plat_net_ap_start();
        } else if (y >= 65 && y < 85) {
            lib_banner("SYNCING...", "WAIT", 1.5f);
            sfx(SFX_OK);
            plat_net_sync();
        } else if (y >= 85 && y < 105) {
            if (plat_net_is_default_server(L.net.server_url)) {
                lib_banner("FIND LAN IP", "SCANNING...", 1.6f);
                sfx(SFX_OK);
                plat_net_find_lan();
            } else {
                lib_banner("VERCEL CLOUD", "DEFAULT SET", 1.6f);
                sfx(SFX_OK);
                plat_net_use_default_server();
            }
        } else if (y >= 105 && y <= 138) {
            L.mode = MODE_SHELF;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
        return;
    }

    if (L.mode == MODE_AP_SETUP) {
        if (y >= 108) {
            plat_net_ap_stop();
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
    }
}

void lib_init(void)
{
    memset(&L, 0, sizeof(L));
    gfx_init();
    L.mode = MODE_SHELF;
    L.sound = 2;
    plat_set_volume_mode(L.sound);
}

void lib_post(const lib_ev_t *e)
{
    plat_lock();
    int nxt = (s_qt + 1) % QLEN;
    if (nxt != s_qh) {
        s_q[s_qt] = *e;
        s_qt = nxt;
    }
    plat_unlock();
}

void lib_post_simple(ev_type_t type, int a, int b)
{
    lib_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    lib_post(&e);
}

void lib_on_catalog(const lib_game_t *games, int count)
{
    plat_lock();
    if (count > LIB_MAX_GAMES) count = LIB_MAX_GAMES;
    if (count < 0) count = 0;
    char prev_id[24] = {0};
    if (L.ngames > 0 && L.cur < L.ngames) snprintf(prev_id, sizeof(prev_id), "%s", L.games[L.cur].id);
    if (count > 0 && games) {
        memcpy(L.games, games, (size_t)count * sizeof(lib_game_t));
        L.ngames = count;
        /* Always select the currently installed cartridge first! */
        int found = -1;
        if (L.slot.valid) {
            for (int i = 0; i < L.ngames; i++)
                if (!strcmp(L.games[i].id, L.slot.id)) { found = i; break; }
        }
        if (found < 0 && prev_id[0]) {
            for (int i = 0; i < L.ngames; i++)
                if (!strcmp(L.games[i].id, prev_id)) { found = i; break; }
        }
        L.cur = found >= 0 ? found : 0;
        L.scroll = (float)L.cur;
        L.scroll_vel = 0;
    } else {
        L.ngames = 0;
        L.cur = 0;
        L.scroll = 0;
        seed_offline_slot_entry();
    }
    refresh_save_mask();
    plat_unlock();
}

void lib_on_slot(const lib_slot_t *slot)
{
    plat_lock();
    if (slot) L.slot = *slot;
    seed_offline_slot_entry();
    if (L.slot.valid && L.ngames > 0) {
        for (int i = 0; i < L.ngames; i++) {
            if (!strcmp(L.games[i].id, L.slot.id)) {
                L.cur = i;
                L.scroll = (float)i;
                break;
            }
        }
    }
    refresh_save_mask();
    plat_unlock();
}

void lib_on_net_status(const lib_net_status_t *st)
{
    plat_lock();
    if (st) {
        lib_inst_st_t old_ist = L.net.inst_st;
        uint32_t old_done = L.net.inst_done, old_tot = L.net.inst_total;
        char old_msg[32];
        memcpy(old_msg, L.net.inst_msg, sizeof(old_msg));
        L.net = *st;
        /* Preserve active install progress unless explicitly updated via lib_on_install_progress */
        if (L.mode == MODE_INSTALL && old_ist != INST_IDLE) {
            L.net.inst_st = old_ist;
            L.net.inst_done = old_done;
            L.net.inst_total = old_tot;
            memcpy(L.net.inst_msg, old_msg, sizeof(L.net.inst_msg));
        }
        /* Automatically exit SoftAP screen once STA Wi-Fi connects */
        if (L.mode == MODE_AP_SETUP && st->wifi == WIFI_CONNECTED) {
            L.mode = MODE_SHELF;
            L.mode_t = 0;
            lib_banner("WIFI READY!", st->ssid, 1.8f);
        }
    }
    plat_unlock();
}

void lib_on_install_progress(lib_inst_st_t st, uint32_t done, uint32_t total, const char *msg)
{
    plat_lock();
    L.net.inst_st = st;
    L.net.inst_done = done;
    L.net.inst_total = total;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "%.31s", msg ? msg : "");
    if (st == INST_DONE) sfx(SFX_WIN);
    else if (st == INST_ERROR) sfx(SFX_ERR);
    plat_unlock();
}

static void drain_events(void)
{
    for (;;) {
        plat_lock();
        if (s_qh == s_qt) { plat_unlock(); break; }
        lib_ev_t e = s_q[s_qh];
        s_qh = (s_qh + 1) % QLEN;
        plat_unlock();

        switch (e.type) {
        case EV_TOUCH_DOWN:
            L.touch = true;
            L.touch_t = 0;
            L.touch_dragged = false;
            L.touch_held_fired = false;
            L.tx0 = L.tx = e.x;
            L.ty0 = L.ty = e.y;
            if (L.mode == MODE_SHELF && L.ngames > 1) {
                L.dragging_shelf = true;
                L.scroll_start = L.scroll;
                L.scroll_vel = 0;
            } else {
                L.dragging_shelf = false;
            }
            break;
        case EV_TOUCH_MOVE: {
            float prev_x = L.tx;
            L.tx = e.x;
            L.ty = e.y;
            if (fabsf(L.tx - L.tx0) > 10.0f || fabsf(L.ty - L.ty0) > 12.0f)
                L.touch_dragged = true;
            if (L.dragging_shelf && L.mode == MODE_SHELF && L.ngames > 1) {
                float raw = L.scroll_start - (L.tx - L.tx0) / 72.0f;
                float lo = -0.35f, hi = (float)(L.ngames - 1) + 0.35f;
                if (raw < lo) raw = lo;
                if (raw > hi) raw = hi;
                L.scroll_vel = -(L.tx - prev_x) / 72.0f;
                L.scroll = raw;
                int nearest = (int)floorf(L.scroll + 0.5f);
                if (nearest < 0) nearest = 0;
                if (nearest >= L.ngames) nearest = L.ngames - 1;
                if (nearest != L.cur) {
                    L.cur = nearest;
                    L.note_page = 0;
                    sfx(SFX_TICK);
                }
            }
            break;
        }
        case EV_TOUCH_UP: {
            bool was_drag = L.touch_dragged;
            bool was_shelf = L.dragging_shelf;
            bool was_held = L.touch_held_fired;
            L.touch = false;
            L.touch_t = 0;
            L.touch_dragged = false;
            L.touch_held_fired = false;
            L.dragging_shelf = false;
            if (was_held) break;
            if (L.mode == MODE_SHELF && was_shelf && was_drag && L.ngames > 1) {
                float projected = L.scroll + L.scroll_vel * 2.2f;
                int target = (int)floorf(projected + 0.5f);
                if (target < 0) target = 0;
                if (target >= L.ngames) target = L.ngames - 1;
                if (target != L.cur) {
                    L.cur = target;
                    L.note_page = 0;
                    sfx(SFX_TICK);
                }
            } else {
                handle_tap(e.x, e.y);
            }
            break;
        }
        case EV_BOOT_UP:
            if (L.mode == MODE_DARK) { L.mode = MODE_SHELF; L.mode_t = 0; }
            else if (L.mode == MODE_SHELF && L.ngames > 1) {
                L.cur = (L.cur + 1) % L.ngames;
                L.note_page = 0;
                sfx(SFX_TICK);
            }
            else if (L.mode == MODE_CONFIRM || L.mode == MODE_INFO || L.mode == MODE_WIFI) {
                L.mode = MODE_SHELF; L.mode_t = 0; sfx(SFX_BACK);
            }
            break;
        case EV_PWR_TAP:
            if (L.mode == MODE_DARK) { L.mode = MODE_SHELF; L.mode_t = 0; }
            else if (L.mode == MODE_SHELF) { L.mode = MODE_WIFI; L.mode_t = 0; sfx(SFX_OK); }
            else if (L.mode == MODE_AP_SETUP) { plat_net_ap_stop(); L.mode = MODE_WIFI; L.mode_t = 0; sfx(SFX_BACK); }
            else if (L.mode != MODE_INSTALL) { L.mode = MODE_SHELF; L.mode_t = 0; sfx(SFX_BACK); }
            break;
        case EV_PWR_HOLD:
            if (L.mode == MODE_DARK) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
            } else if (L.mode == MODE_WIFI) {
                /* Holding PWR inside Wi-Fi screen immediately starts Wi-Fi Setup AP */
                L.mode = MODE_AP_SETUP;
                L.mode_t = 0;
                sfx(SFX_OK);
                plat_net_ap_start();
            } else if (L.mode == MODE_AP_SETUP) {
                plat_net_ap_stop();
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode != MODE_INSTALL) {
                /* Holding PWR anywhere in Library opens Wi-Fi & Server Setup! */
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            break;
        case EV_NET_SYNC:
            plat_net_sync();
            break;
        case EV_NET_INSTALL:
            if (e.a >= 0 && e.a < L.ngames) {
                L.cur = e.a;
                trigger_primary_action();
            }
            break;
        case EV_NET_PLAY:
            plat_net_play_slot();
            break;
        case EV_NET_AP_TOGGLE:
            if (L.mode == MODE_AP_SETUP) { plat_net_ap_stop(); L.mode = MODE_SHELF; }
            else { L.mode = MODE_AP_SETUP; L.mode_t = 0; plat_net_ap_start(); }
            break;
        default: break;
        }
    }
}

void lib_tick(float t, float dt)
{
    if (dt > 0.1f) dt = 0.1f;
    L.t = t;
    L.mode_t += dt;
    if (L.banner_t > 0) L.banner_t = fmaxf(0, L.banner_t - dt);
    if (!L.dragging_shelf) {
        float target = (float)L.cur;
        float diff = target - L.scroll;
        if (fabsf(diff) < 0.004f) L.scroll = target;
        else L.scroll += diff * fminf(1.0f, dt * 14.0f);
    }
    if (L.touch && !L.touch_dragged && !L.touch_held_fired && L.mode == MODE_SHELF) {
        L.touch_t += dt;
        if (L.touch_t >= 0.85f) {
            L.touch_held_fired = true;
            L.dragging_shelf = false;
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
        }
    }
    drain_events();
}

void lib_frame_begin(void) { draw_prepare(); }
void lib_draw(const band_t *B) { draw_band(B); }

int lib_frame_ms(void)
{
    if (L.mode == MODE_DARK) return 200;
    if (L.mode == MODE_INSTALL || L.dragging_shelf || fabsf((float)L.cur - L.scroll) > 0.01f) return 16;
    return 40;
}

uint8_t lib_brightness(void) { return L.mode == MODE_DARK ? 0 : 0xD8; }

void lib_status(char *buf, int n)
{
    static const char *const MN[] = {"SHELF", "CONFIRM", "INFO", "INSTALL", "WIFI", "AP_SETUP", "DARK"};
    static const char *const WN[] = {"OFF", "CONN", "ONLINE", "AP", "ERR"};
    const char *cur_id = (L.ngames > 0 && L.cur < L.ngames) ? L.games[L.cur].id : "none";
    const char *cur_ver = (L.ngames > 0 && L.cur < L.ngames) ? L.games[L.cur].ver : "0";
    snprintf(buf, (size_t)n,
             "mode=%s wifi=%s ip=%s srv=%s synced=%d games=%d cur=%d:%s@%s save=%d slot=%s@%s inst=%d:%lu/%lu",
             L.mode < 7 ? MN[L.mode] : "?",
             L.net.wifi < 5 ? WN[L.net.wifi] : "?",
             L.net.ip[0] ? L.net.ip : "-",
             L.net.server_url[0] ? L.net.server_url : "-",
             (int)L.net.synced,
             L.ngames, L.cur, cur_id, cur_ver,
             (int)lib_has_save(L.cur),
             L.slot.valid ? L.slot.id : "none",
             L.slot.valid ? L.slot.ver : "0",
             (int)L.net.inst_st,
             (unsigned long)L.net.inst_done,
             (unsigned long)L.net.inst_total);
}

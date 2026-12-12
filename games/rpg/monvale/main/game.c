// Monster Vale main loop: Walking Fantasy World, Camp Sign, World Map, 64-Creature Encyclopedia,
// System Menu, Clean 3-Button Combat, Auto-Popup 2P Bet PvP, and Bit-Packed Flash Save!
#include "game_int.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(save_rec_t) <= 480, "save_rec_t exceeds store.c slot payload!");

world_t W;

static uint32_t s_rng = 0x4D4F4E56u;
static float s_pvp_cd = 0;
#define QLEN 24
static game_ev_t s_q[QLEN];
static int s_qh, s_qt;

uint32_t wrand(void)
{
    uint32_t x = s_rng;
    if (!x) x = 0x4D4F4E56u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng = x;
    return x;
}

int wrandi(int n)
{
    if (n <= 1) return 0;
    return (int)(wrand() % (uint32_t)n);
}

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

/* --- Collection helpers (supports up to all 64 creatures!) --- */

int game_active_count(void)
{
    return W.nmon < PARTY_MAX ? W.nmon : PARTY_MAX;
}

bool game_add_mon(const mon_t *m)
{
    if (!m || !m->used) return false;
    dex_mark_caught(m->sp);
    if (W.nmon < MAX_OWNED) {
        W.box[W.nmon] = *m;
        W.box[W.nmon].used = true;
        W.nmon++;
        return true;
    }
    if (m->won_pvp) {
        int worst = PARTY_MAX;
        for (int i = PARTY_MAX + 1; i < MAX_OWNED; i++)
            if (W.box[i].lv < W.box[worst].lv) worst = i;
        W.box[worst] = *m;
        W.box[worst].used = true;
        return true;
    }
    return false;
}

bool game_remove_mon(int slot)
{
    if (slot < 0 || slot >= W.nmon) return false;
    for (int i = slot + 1; i < W.nmon; i++) W.box[i - 1] = W.box[i];
    W.nmon--;
    memset(&W.box[W.nmon], 0, sizeof(W.box[W.nmon]));
    if (W.nmon == 0) {
        mon_t egg;
        mon_make(&egg, W.starter_idx % 3, 1, false);
        game_add_mon(&egg);
        game_banner("NEW PARTNER!", "HATCHED LV 1", 2.0f);
    }
    return true;
}

void game_make_lead(int slot)
{
    if (slot <= 0 || slot >= W.nmon) return;
    mon_t picked = W.box[slot];
    for (int i = slot; i > 0; i--) W.box[i] = W.box[i - 1];
    W.box[0] = picked;
    game_save_now();
}

void game_heal_all(void)
{
    for (int i = 0; i < W.nmon; i++)
        if (W.box[i].used) W.box[i].hp = (int16_t)mon_max_hp(W.box[i].sp, W.box[i].lv);
}

void game_sync_party_from_battle(void)
{
    int n = game_active_count();
    if (B.my_n < n) n = B.my_n;
    for (int i = 0; i < n; i++) {
        W.box[i].lv = B.my[i].lv;
        W.box[i].xp = B.my[i].xp;
        W.box[i].hp = B.my[i].hp;
    }
}

void game_on_battle_done(void)
{
    bool lost_pve = (B.type != BTYPE_PVP && B.result == 1);
    W.mode = MODE_FIELD;
    W.mode_t = 0;
    W.banner_t = 0;
    s_pvp_cd = 1.5f;
    if (lost_pve) {
        W.px = W.fx = 24;
        W.py = W.fy = 24;
        W.mv = 1.0f;
        W.dir = DIR_DOWN;
        game_heal_all();
        game_sfx(SFX_HEAL);
    }
}

/* --- Bit-Level Packed Save / Load (288 bytes total for all 64 owned creatures + 64-bit Dex!) --- */

void game_save_now(void)
{
    save_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.ver = 4;
    rec.sound = W.sound;
    rec.starter_picked = W.starter_picked ? 1 : 0;
    rec.nmon = W.nmon;
    rec.npc_wins = W.npc_wins;
    rec.pvp_wins = W.mp.pvp_wins;
    rec.pvp_losses = W.mp.pvp_losses;
    rec.px = (int8_t)W.px;
    rec.py = (int8_t)W.py;
    rec.dex_seen = W.dex_seen;
    rec.dex_caught = W.dex_caught;
    for (int i = 0; i < W.nmon && i < MAX_OWNED; i++)
        rec.box_pack[i] = mon_pack(&W.box[i]);
    plat_save(&rec, sizeof(rec));
}

static void game_load_save(void)
{
    save_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    size_t n = plat_load(&rec, sizeof(rec));
    if (n != sizeof(rec) || rec.ver != 4) return;
    W.sound = rec.sound % 3;
    W.starter_picked = (rec.starter_picked != 0) && (rec.nmon > 0);
    W.nmon = rec.nmon <= MAX_OWNED ? rec.nmon : MAX_OWNED;
    W.npc_wins = rec.npc_wins;
    W.mp.pvp_wins = rec.pvp_wins;
    W.mp.pvp_losses = rec.pvp_losses;
    W.dex_seen = rec.dex_seen;
    W.dex_caught = rec.dex_caught;
    if (rec.px > 0 && rec.px < MAP_W - 1 && rec.py > 0 && rec.py < MAP_H - 1 &&
        world_walkable(rec.px, rec.py)) {
        W.px = W.fx = rec.px;
        W.py = W.fy = rec.py;
    }
    int count = 0;
    for (int i = 0; i < W.nmon && i < MAX_OWNED; i++) {
        mon_unpack(rec.box_pack[i], &W.box[count]);
        if (W.box[count].used) {
            dex_mark_caught(W.box[count].sp);
            count++;
        }
    }
    W.nmon = (uint8_t)count;
    if (W.starter_picked && W.nmon > 0) W.mode = MODE_FIELD;
    plat_set_volume_mode(W.sound);
}

/* --- Overworld Walking & Interactions --- */

static void try_step(int dx, int dy)
{
    if (dx < 0) W.dir = DIR_LEFT;
    else if (dx > 0) W.dir = DIR_RIGHT;
    else if (dy < 0) W.dir = DIR_UP;
    else if (dy > 0) W.dir = DIR_DOWN;

    int nx = W.px + dx, ny = W.py + dy;
    uint8_t tile = world_tile(nx, ny);

    if (tile == WT_SHRINE) {
        game_heal_all();
        game_banner("FULL HP!", "", 1.1f);
        game_sfx(SFX_HEAL);
        game_save_now();
        W.touch = false;
        return;
    }

    /* Camp Signpost: invites players to explore out and capture all 64 creatures! */
    if (tile == WT_SIGN) {
        game_banner("GO EXPLORE!", "CATCH ALL 64!", 2.2f);
        game_sfx(SFX_OK);
        W.touch = false;
        return;
    }

    /* Walk/bump directly into Player 2 in the world -> start Bet PvP! */
    if (s_pvp_cd <= 0 && W.mp.linked && W.mp.peer_valid && !W.mp.peer_in_battle &&
        nx == W.mp.px && ny == W.mp.py &&
        (W.px != W.mp.px || W.py != W.mp.py)) {
        W.touch = false;
        mp_wager_enter();
        return;
    }

    int npc = world_npc_at(nx, ny);
    if (npc >= 0) {
        W.touch = false;
        battle_start_npc(npc);
        return;
    }

    if (!world_walkable(nx, ny)) return;

    W.fx = W.px; W.fy = W.py;
    W.px = (int16_t)nx; W.py = (int16_t)ny;
    W.mv = 0.0f;
    W.step_frame ^= 1;

    if (!W.enc_off && world_is_wild(tile)) {
        W.danger += 22 + wrandi(26);
        if (W.danger >= 100) {
            W.danger = 0;
            uint8_t sp = 0, lv = 2;
            int z = world_zone(W.px, W.py);
            world_roll_wild(z, &sp, &lv);
            W.touch = false;
            battle_start_wild(sp, lv, (uint8_t)z);
        }
    } else if (W.danger > 0) {
        W.danger = W.danger > 10 ? W.danger - 10 : 0;
    }
}

static void open_dex(void)
{
    W.mode = MODE_DEX;
    W.mode_t = 0;
    W.banner_t = 0;
    W.touch = false;
    game_sfx(SFX_OK);
}

/* --- Touch Dispatch --- */

static void handle_tap(float x, float y)
{
    if (W.mode == MODE_DARK) {
        W.mode = W.starter_picked ? MODE_FIELD : MODE_STARTER;
        W.mode_t = 0;
        return;
    }

    if (W.mode == MODE_STARTER) {
        if (y >= 34 && y <= 76 && x < 54) {
            W.starter_idx = (uint8_t)((W.starter_idx + 2) % 3);
            game_sfx(SFX_TICK);
        } else if (y >= 34 && y <= 76 && x > 101) {
            W.starter_idx = (uint8_t)((W.starter_idx + 1) % 3);
            game_sfx(SFX_TICK);
        } else if (y >= 102 && y <= 134 && x >= 30 && x <= 125) {
            mon_t st;
            mon_make(&st, W.starter_idx % 3, 3, false);
            W.nmon = 0;
            memset(W.box, 0, sizeof(W.box));
            game_add_mon(&st);
            W.dex_idx = st.sp;
            W.starter_picked = true;
            int sx = (W.mp.linked && !W.mp.is_host) ? 25 : 23;
            W.px = W.fx = (int16_t)sx;
            W.py = W.fy = 24;
            W.dir = (sx < 24) ? DIR_RIGHT : DIR_LEFT;
            W.mv = 1.0f;
            W.mode = MODE_FIELD;
            W.mode_t = 0;
            game_save_now();
            game_sfx(SFX_TAME_OK);
        }
        return;
    }

    if (W.mode == MODE_FIELD) {
        /* Lower two clean buttons: Left = MAP, Right = MENU */
        if (y >= 123) {
            if (x >= 30 && x < 77) {
                W.mode = MODE_MAP;
                W.mode_t = 0;
                W.banner_t = 0;
                game_sfx(SFX_OK);
            } else if (x >= 77 && x <= 125) {
                W.mode = MODE_MENU;
                W.mode_t = 0;
                W.banner_t = 0;
                game_sfx(SFX_OK);
            }
            return;
        }
        /* Direct tap on P2 companion on map opens Bet PvP! */
        if (s_pvp_cd <= 0 && W.mp.linked && W.mp.peer_valid) {
            int p2wx, p2wy;
            mp_peer_world_xy(&p2wx, &p2wy);
            float my_wx = ((float)W.fx + (float)(W.px - W.fx) * W.mv) * (float)TS + 8.0f;
            float my_wy = ((float)W.fy + (float)(W.py - W.fy) * W.mv) * (float)TS + 8.0f;
            float p2sx = (float)(p2wx + 8) - (my_wx - (float)LC);
            float p2sy = (float)(p2wy + 8) - (my_wy - (float)LC);
            if (fabsf(x - p2sx) < 15.0f && fabsf(y - p2sy) < 15.0f) {
                mp_wager_enter();
                return;
            }
        }
        return;
    }

    if (W.mode == MODE_BATTLE) { battle_tap(x, y); return; }

    if (W.mode == MODE_MAP) {
        if (y >= 118) {
            if (x < 77) open_dex();
            else { W.mode = MODE_FIELD; game_sfx(SFX_BACK); }
        }
        return;
    }

    if (W.mode == MODE_DEX) {
        if (y >= 34 && y <= 70) {
            if (x < 55) { W.dex_idx = (uint8_t)((W.dex_idx + MON_SPECIES - 1) % MON_SPECIES); game_sfx(SFX_TICK); }
            else if (x > 100) { W.dex_idx = (uint8_t)((W.dex_idx + 1) % MON_SPECIES); game_sfx(SFX_TICK); }
        } else if (y >= 114 && y <= 136) {
            if (x < 58) { W.dex_idx = (uint8_t)((W.dex_idx + MON_SPECIES - 8) % MON_SPECIES); game_sfx(SFX_TICK); }
            else if (x <= 96) { W.mode = MODE_FIELD; game_sfx(SFX_BACK); }
            else { W.dex_idx = (uint8_t)((W.dex_idx + 8) % MON_SPECIES); game_sfx(SFX_TICK); }
        }
        return;
    }

    if (W.mode == MODE_MENU) {
        int r = big_row(x, y, 5);
        if (r == 0)      { open_dex(); }
        else if (r == 1) { W.mode = MODE_TEAM; W.team_scroll = 0; game_sfx(SFX_OK); }
        else if (r == 2) { W.mode = MODE_BT; game_sfx(SFX_OK); }
        else if (r == 3) {
            W.sound = (uint8_t)((W.sound + 1) % 3);
            plat_set_volume_mode(W.sound);
            game_save_now();
            game_sfx(SFX_OK);
        } else if (r == 4) {
            if (x < LC) {
                game_save_now();
                game_sfx(SFX_OK);
                plat_open_library();
            } else {
                W.mode = MODE_FIELD;
                game_sfx(SFX_BACK);
            }
        }
        return;
    }

    if (W.mode == MODE_TEAM) {
        if (y >= 110 && y <= 134) {
            if (x < 57) { if (W.team_scroll > 0) W.team_scroll--; game_sfx(SFX_TICK); }
            else if (x <= 97) { W.mode = MODE_FIELD; game_sfx(SFX_BACK); }
            else { if ((W.team_scroll + 1) * 4 < W.nmon) W.team_scroll++; game_sfx(SFX_TICK); }
            return;
        }
        if (y >= 32 && y <= 108 && x >= 18 && x <= 137) {
            int r = (int)((y - 32.0f) / 19.0f);
            int idx = W.team_scroll * 4 + r;
            if (r >= 0 && r < 4 && idx < W.nmon) {
                if (idx > 0) { game_make_lead(idx); W.team_scroll = 0; }
                game_sfx(SFX_OK);
            }
        }
        return;
    }

    if (W.mode == MODE_WAGER) {
        if (W.mp.wager_stage == WAGER_PICK) {
            if (y >= 32 && y <= 89 && x >= 20 && x <= 135) {
                int r = (int)((y - 32.0f) / 19.0f);
                int idx = W.wager_scroll * 3 + r;
                if (r >= 0 && r < 3 && idx < W.nmon) mp_wager_pick_bet(idx);
            } else if (y >= 90 && y <= 108 && x >= 26 && x <= 129) {
                mp_wager_pick_bet(-1);
            } else if (y >= 109 && y <= 134) {
                if (x < 57) { if (W.wager_scroll > 0) W.wager_scroll--; game_sfx(SFX_TICK); }
                else if (x <= 97) { s_pvp_cd = 1.5f; mp_wager_decline(); }
                else { if ((W.wager_scroll + 1) * 3 < W.nmon) W.wager_scroll++; game_sfx(SFX_TICK); }
            }
        } else {
            if (y >= 88 && y <= 108 && x >= 24 && x <= 131) {
                mp_wager_accept();
            } else if (y >= 109 && y <= 134) {
                if (x < 77) { W.mp.wager_stage = WAGER_PICK; W.mp.my_accepted = false; game_sfx(SFX_TICK); }
                else { s_pvp_cd = 1.5f; mp_wager_decline(); }
            }
        }
        return;
    }

    if (W.mode == MODE_BT) {
        if (y >= 105 && y <= 132) {
            if (x < 77) {
                W.sound = (uint8_t)((W.sound + 1) % 3);
                plat_set_volume_mode(W.sound);
                game_save_now();
                game_sfx(SFX_OK);
            } else {
                W.mode = W.starter_picked ? MODE_FIELD : MODE_STARTER;
                game_sfx(SFX_BACK);
            }
            return;
        }
        int r = big_row(x, y, 4);
        if (r == 0)      { mp_auto(); game_sfx(SFX_OK); }
        else if (r == 1) { mp_start(true); game_sfx(SFX_OK); }
        else if (r == 2) { mp_start(false); game_sfx(SFX_OK); }
        else if (r == 3) { mp_stop(); game_sfx(SFX_BACK); }
    }
}

/* --- Public Game Interface --- */

void game_init(void)
{
    memset(&W, 0, sizeof(W));
    gfx_init();
    mons_init();
    world_init();
    mp_init();
    s_rng = plat_rand() ^ 0x4D4F4E56u;
    W.sound = 2;
    W.px = W.fx = 24;
    W.py = W.fy = 24;
    W.mv = 1.0f;
    W.dir = DIR_DOWN;
    W.mode = MODE_STARTER;
    game_load_save();
    mp_auto();
}

void game_post(const game_ev_t *e)
{
    plat_lock();
    int nxt = (s_qt + 1) % QLEN;
    if (nxt != s_qh) {
        s_q[s_qt] = *e;
        s_qt = nxt;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = { .type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b };
    game_post(&e);
}

static void drain_events(void)
{
    for (;;) {
        plat_lock();
        if (s_qh == s_qt) { plat_unlock(); break; }
        game_ev_t e = s_q[s_qh];
        s_qh = (s_qh + 1) % QLEN;
        plat_unlock();

        switch (e.type) {
        case EV_TOUCH_DOWN:
            W.touch = true; W.touch_moved = false;
            W.tx = W.tx0 = e.x; W.ty = W.ty0 = e.y;
            W.touch_t0 = W.t;
            break;
        case EV_TOUCH_MOVE:
            W.tx = e.x; W.ty = e.y;
            if (fabsf(W.tx - W.tx0) > 8.0f || fabsf(W.ty - W.ty0) > 8.0f) W.touch_moved = true;
            break;
        case EV_TOUCH_UP: {
            bool was_touch = W.touch;
            W.touch = false;
            float tap_dt = W.t - W.touch_t0;
            if (was_touch && (W.mode != MODE_FIELD || (!W.touch_moved && tap_dt < 0.28f)))
                handle_tap(e.x, e.y);
            break;
        }
        case EV_BOOT_UP:
            /* Physical BOOT button directly toggles the 64-Creature Encyclopedia! */
            if (W.mode == MODE_DARK) W.mode = W.starter_picked ? MODE_FIELD : MODE_STARTER;
            else if (W.mode == MODE_FIELD) open_dex();
            else if (W.mode == MODE_DEX || W.mode == MODE_MAP || W.mode == MODE_MENU ||
                     W.mode == MODE_TEAM || W.mode == MODE_BT) { W.mode = MODE_FIELD; game_sfx(SFX_BACK); }
            else if (W.mode == MODE_BATTLE) battle_boot();
            else if (W.mode == MODE_WAGER) { s_pvp_cd = 1.5f; mp_wager_decline(); }
            break;
        case EV_PWR_TAP:
            if (W.mode == MODE_DARK) W.mode = W.starter_picked ? MODE_FIELD : MODE_STARTER;
            else if (W.mode == MODE_FIELD) { W.mode = MODE_MENU; W.mode_t = 0; game_sfx(SFX_OK); }
            else if (W.mode == MODE_BATTLE) battle_boot();
            else if (W.mode == MODE_WAGER) { s_pvp_cd = 1.5f; mp_wager_decline(); }
            else { W.mode = MODE_FIELD; game_sfx(SFX_BACK); }
            break;
        case EV_PWR_HOLD:
            if (W.starter_picked) game_save_now();
            mp_stop();
            plat_hush();
            plat_open_library();
            if (W.mode == MODE_DARK) W.mode = W.starter_picked ? MODE_FIELD : MODE_STARTER;
            else W.mode = MODE_DARK;
            break;
        case EV_WARP:
            if (e.a > 0 && e.a < MAP_W - 1 && e.b > 0 && e.b < MAP_H - 1 &&
                world_walkable(e.a, e.b)) {
                W.px = W.fx = e.a; W.py = W.fy = e.b; W.mv = 1.0f;
            }
            break;
        case EV_SET:
            switch (e.a) {
            case SET_LEVEL:
                if (W.nmon > 0) {
                    W.box[0].lv = (uint8_t)clampi(e.b, 1, 30);
                    W.box[0].hp = (int16_t)mon_max_hp(W.box[0].sp, W.box[0].lv);
                }
                break;
            case SET_WILD:
                if (W.nmon > 0) battle_start_wild((uint8_t)(e.b & 0x3F) % MON_SPECIES,
                                                  (uint8_t)clampi((e.b >> 6) & 0x1F, 1, 30), Z_MEADOW);
                break;
            case SET_NPC:
                if (W.nmon > 0) battle_start_npc(e.b % NPC_CNT);
                break;
            case SET_HEAL:  game_heal_all(); break;
            case SET_ENC:   W.enc_off = (e.b == 0); break;
            case SET_SOUND: W.sound = (uint8_t)(e.b % 3); plat_set_volume_mode(W.sound); break;
            }
            break;
        case EV_MP:
            if (e.a == MP_CMD_OFF)          mp_stop();
            else if (e.a == MP_CMD_HOST)    mp_start(true);
            else if (e.a == MP_CMD_JOIN)    mp_start(false);
            else if (e.a == MP_CMD_AUTO)    mp_auto();
            else if (e.a == MP_CMD_BET)     { if (W.mode != MODE_WAGER) mp_wager_enter(); mp_wager_pick_bet(e.b); }
            else if (e.a == MP_CMD_ACCEPT)  mp_wager_accept();
            else if (e.a == MP_CMD_DECLINE) { s_pvp_cd = 1.5f; mp_wager_decline(); }
            break;
        default: break;
        }
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)m;
    if (dt > 0.10f) dt = 0.10f;
    W.t = t;
    W.mode_t += dt;
    if (W.banner_t > 0) W.banner_t = fmaxf(0, W.banner_t - dt);
    if (s_pvp_cd > 0) s_pvp_cd = fmaxf(0, s_pvp_cd - dt);

    drain_events();
    mp_tick(dt);

    if (W.mode == MODE_FIELD) {
        if (W.mv < 1.0f) {
            W.mv += dt * 5.6f;
            if (W.mv >= 1.0f) { W.mv = 1.0f; W.fx = W.px; W.fy = W.py; }
        }
        if (W.touch && W.mv >= 1.0f && W.ty < 124.0f) {
            float dx = W.tx - (float)LC, dy = W.ty - (float)LC;
            if (dx * dx + dy * dy > 81.0f) {
                if (fabsf(dx) > fabsf(dy)) try_step(dx > 0 ? 1 : -1, 0);
                else try_step(0, dy > 0 ? 1 : -1);
            }
        }
    } else if (W.mode == MODE_BATTLE) {
        battle_step(dt);
    }
}

void game_frame_begin(void) { draw_prepare(); }
void game_draw(const band_t *B) { draw_band(B); }

int game_frame_ms(void)
{
    if (W.mode == MODE_DARK) return 200;
    if (W.mode == MODE_BATTLE) return 16;
    if (W.mode == MODE_FIELD && (W.mv < 1.0f || mp_peer_animating() || W.touch)) return 16;
    return 33;
}

uint8_t game_brightness(void) { return W.mode == MODE_DARK ? 0 : 0xD8; }

void game_sound(game_sound_t *s)
{
    if (W.mode == MODE_DARK || W.sound == 0) { s->song = 0; s->paused = true; return; }
    s->paused = false;
    s->song = (W.mode == MODE_BATTLE) ? (B.type == BTYPE_PVP ? 3 : 2) : 1;
}

void game_status(char *buf, int n)
{
    static const char *const MN[] = {
        "STARTER", "FIELD", "BATTLE", "MAP", "DEX", "MENU", "TEAM", "WAGER", "BT", "DARK"
    };
    const char *lead_name = W.nmon > 0 ? mon_sp_name(W.box[0].sp) : "NONE";
    int lead_lv = W.nmon > 0 ? W.box[0].lv : 0;
    int lead_hp = W.nmon > 0 ? W.box[0].hp : 0;
    snprintf(buf, (size_t)n,
             "mode=%s pos=%d,%d zone=%s nmon=%u dex=%d/%d lead=%s L%d hp=%d npcW=%u mp=%s p2=%d wager=%u btype=%u bstage=%u bres=%d pvpW=%u pvpL=%u mw=%u ml=%u",
             W.mode < 10 ? MN[W.mode] : "?",
             (int)W.px, (int)W.py, ZONE_NAMES[world_zone(W.px, W.py)],
             (unsigned)W.nmon, dex_count(W.dex_caught), MON_SPECIES,
             lead_name, lead_lv, lead_hp, (unsigned)W.npc_wins,
             mp_state_name(), (int)W.mp.linked, (unsigned)W.mp.wager_stage,
             (unsigned)B.type, (unsigned)B.stage, (int)B.result,
             (unsigned)W.mp.pvp_wins, (unsigned)W.mp.pvp_losses,
             (unsigned)W.mp.mons_won, (unsigned)W.mp.mons_lost);
}

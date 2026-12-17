// RETRO PING PONG — Classic Arcade Table Tennis Engine with Spin Curve, Power Smash,
// 3 Retro AI Rivals, Auto-Zeroed Gyro + Touch Controls, 2P Tabletop & 2P BLE Duels!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F        3.14159265f
#define SAVE_MAGIC  0x504E4731u /* "PNG1" */
#define EV_QSIZE    32

pong_t P;

static game_ev_t s_q[EV_QSIZE];
static volatile int s_qh, s_qt;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int   irand(int n) { return n > 0 ? (int)(plat_rand() % (uint32_t)n) : 0; }
static float frand(void) { return (float)(plat_rand() & 0xFFFFu) / 65535.0f; }

void pong_save_persist(void)
{
    P.save.magic = SAVE_MAGIC;
    plat_save(&P.save, sizeof(P.save));
}

void pong_set_banner(const char *txt, float secs)
{
    snprintf(P.banner, sizeof(P.banner), "%.19s", txt ? txt : "");
    P.banner_t = secs;
}

void pong_spawn_sparks(float cx, float cy, uint8_t col, int count, float spd)
{
    for (int k = 0; k < count; k++) {
        int slot = -1;
        for (int i = 0; i < MAX_PARTS; i++) {
            if (P.parts[i].life <= 0) { slot = i; break; }
        }
        if (slot < 0) slot = irand(MAX_PARTS);
        float ang = frand() * 2.0f * PI_F;
        float v = spd * (0.4f + 0.9f * frand());
        P.parts[slot] = (part_t){
            .x = cx, .y = cy,
            .vx = cosf(ang) * v, .vy = sinf(ang) * v,
            .life = 0.25f + 0.30f * frand(),
            .col = col,
            .sz = (uint8_t)(1 + (irand(3) == 0 ? 1 : 0)),
        };
    }
}

static void emit_sfx(sfx_t s)
{
    plat_sfx(s);
    if (P.mode == MODE_2P_BLE && P.mp_is_host) mp_note_sfx((uint8_t)(s + 1));
}

static void reset_ball_for_serve(int who)
{
    P.serving = true;
    P.serve_who = who & 1;
    P.serve_t = 1.05f;
    P.bx = (float)COURT_W * 0.5f;
    P.by = (who == 0) ? (COURT_H - 26.0f) : 26.0f;
    P.bvx = 0;
    P.bvy = 0;
    P.bspin = 0;
    P.ball_fire = false;
    P.rally = 0;
    for (int i = 0; i < TRAIL_N; i++) {
        P.trail[i] = (trail_t){P.bx, P.by, 0};
    }
}

static void launch_serve(void)
{
    if (!P.serving) return;
    P.serving = false;
    float base_spd = (P.mode == MODE_1P)
                   ? (P.save.diff == DIFF_ROOKIE ? 96.0f : (P.save.diff == DIFF_PRO ? 114.0f : 132.0f))
                   : 112.0f;
    float dir_y = (P.serve_who == 0) ? -1.0f : 1.0f;
    float ang = (frand() - 0.5f) * 0.75f;
    P.bvx = sinf(ang) * base_spd;
    P.bvy = dir_y * cosf(ang) * base_spd;
    P.bspin = 0;
    P.ball_fire = false;
    emit_sfx(SFX_SERVE);
}

void pong_start_match(pmode_t mode)
{
    P.mode = mode;
    P.st = ST_PLAY;
    P.p1_x = (float)COURT_W * 0.5f;
    P.p2_x = (float)COURT_W * 0.5f;
    P.p2_target_x = P.p2_x;
    P.p1_vx = P.p2_vx = 0;
    P.score_p1 = 0;
    P.score_p2 = 0;
    P.win_pts = (mode == MODE_1P && P.save.diff == DIFF_CHAMP) ? 11 : 7;
    P.rally = 0;
    P.best_match_rally = 0;
    P.p1_charge = 0;
    P.p2_charge = 0;
    P.p1_smash_win = 0;
    P.p2_smash_win = 0;
    P.p1_hit_fx = 0;
    P.p2_hit_fx = 0;
    P.shake_t = 0;
    P.score_flash_t = 0;
    P.mp_rematch_me = false;
    P.mp_rematch_peer = false;
    P.gyro_need_zero = true;
    memset(P.parts, 0, sizeof(P.parts));
    reset_ball_for_serve(0);
    if (mode == MODE_1P) {
        static const char *const DN[3] = {"VS ROOKIE", "VS PRO", "VS CHAMP!"};
        pong_set_banner(DN[P.save.diff % 3], 1.2f);
    } else if (mode == MODE_2P_LOCAL) {
        pong_set_banner("2P TABLETOP!", 1.2f);
    }
}

static void record_match_end(uint8_t winner)
{
    P.st = ST_GAMEOVER;
    P.winner = winner;
    bool changed = false;
    if (P.best_match_rally > P.save.best_rally) {
        P.save.best_rally = P.best_match_rally;
        changed = true;
    }
    if (winner == 0) {
        if (P.mode == MODE_1P) P.save.wins_1p++;
        else P.save.wins_2p++;
        changed = true;
        plat_sfx(SFX_WIN);
    } else {
        plat_sfx(SFX_LOSE);
    }
    if (changed) pong_save_persist();
}

void pong_apply_remote_state(float bx, float by, float bvx, float bvy, float spin,
                             float opp_x, uint8_t s1, uint8_t s2, uint8_t rally,
                             uint8_t flags, uint8_t sfx_code)
{
    bool scored = (s1 != P.score_p1 || s2 != P.score_p2);
    bool was_fire = P.ball_fire;

    if (scored || (flags & 2u) || sfx_code != 0) {
        P.bx = bx;
        P.by = by;
    } else {
        P.bx += (bx - P.bx) * 0.65f;
        P.by += (by - P.by) * 0.65f;
    }
    P.bvx = bvx;
    P.bvy = bvy;
    P.bspin = spin;
    P.p2_target_x = opp_x;
    P.score_p1 = s1;
    P.score_p2 = s2;
    P.rally = rally;
    if (rally > P.best_match_rally) P.best_match_rally = rally;
    P.ball_fire = (flags & 1u) != 0;
    P.serving = (flags & 2u) != 0;
    P.serve_who = (flags >> 2) & 1u;
    P.p1_charge = (flags >> 5) & 3u;

    if (P.ball_fire && !was_fire) {
        P.shake_t = 0.22f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 12, 14, 90.0f);
    }
    if (scored) {
        P.score_flash_t = 0.45f;
        P.shake_t = 0.16f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 11, 16, 75.0f);
    }
    if (sfx_code >= 1 && sfx_code <= SFX_COUNT) {
        sfx_t s = (sfx_t)(sfx_code - 1);
        plat_sfx(s);
        if (s == SFX_PING || s == SFX_SMASH) P.p1_hit_fx = 0.18f;
        else if (s == SFX_PONG) P.p2_hit_fx = 0.18f;
    }
    if ((flags & 8u) && P.st == ST_PLAY) {
        record_match_end((flags >> 4) & 1u);
    }
}

static void trigger_smash_window(int who)
{
    if (who == 0) {
        if (P.serving && P.serve_who == 0) { launch_serve(); return; }
        P.p1_smash_win = 0.28f;
        if (P.p1_charge >= 3) pong_set_banner("SMASH READY!", 0.45f);
    } else {
        if (P.serving && P.serve_who == 1) { launch_serve(); return; }
        P.p2_smash_win = 0.28f;
    }
}

/* ------------------------------------------------------------------ Physics & AI */

static void update_ai_paddle(float dt)
{
    /* Retro AI Rival tracks predicted intercept with difficulty-tuned speed & human imperfection */
    static const float AI_SPD[3]  = {72.0f, 108.0f, 146.0f};
    static const float AI_ERR[3]  = {14.0f,   7.5f,   3.0f};
    int d = P.save.diff % 3;

    float target = (float)COURT_W * 0.5f;
    if (!P.serving && P.bvy < 0) {
        /* Ball approaching top AI paddle */
        float time_to_top = (P.by - 11.0f) / (-P.bvy + 1.0f);
        if (time_to_top > 0 && time_to_top < 2.5f) {
            float pred = P.bx + P.bvx * time_to_top + P.bspin * 38.0f * time_to_top * time_to_top * 0.5f;
            /* Mirror off side walls */
            while (pred < 0 || pred > COURT_W) {
                if (pred < 0) pred = -pred;
                if (pred > COURT_W) pred = 2.0f * COURT_W - pred;
            }
            /* Slight wavy human aim offset + corner-attack bias on Pro/Champ */
            float wobble = sinf(P.t * 3.1f + (float)P.rally) * AI_ERR[d];
            float aim = (d >= DIFF_PRO) ? ((P.p1_x < COURT_W * 0.5f) ? -6.0f : 6.0f) : 0.0f;
            target = pred + wobble + aim;
        }
        /* Champ AI occasionally unleashes a Smash! */
        if (d == DIFF_CHAMP && P.p2_charge >= 3 && P.by < 34.0f && irand(4) == 0) {
            P.p2_smash_win = 0.25f;
        }
    } else {
        /* Return lazily near center while ball goes away */
        target = (float)COURT_W * 0.5f + sinf(P.t * 1.6f) * 14.0f;
    }

    float half_w = PAD_W * 0.5f;
    target = clampf(target, half_w + 2.0f, COURT_W - half_w - 2.0f);
    float diff = target - P.p2_x;
    float step = AI_SPD[d] * dt;
    float prev = P.p2_x;
    if (fabsf(diff) <= step) P.p2_x = target;
    else P.p2_x += (diff > 0 ? step : -step);
    P.p2_vx = (P.p2_x - prev) / dt;
}

static void step_ball_physics(float dt)
{
    if (P.serving) {
        float px = (P.serve_who == 0) ? P.p1_x : P.p2_x;
        P.bx = px;
        P.by = (P.serve_who == 0) ? (COURT_H - 22.0f) : 22.0f;
        P.serve_t -= dt;
        if (P.serve_t <= 0) launch_serve();
        return;
    }

    /* Record comet trail */
    P.trail[P.trail_head] = (trail_t){P.bx, P.by, P.ball_fire ? 1 : 0};
    P.trail_head = (P.trail_head + 1) % TRAIL_N;

    /* Apply curved English spin acceleration! */
    float prev_y = P.by;
    P.bvx += P.bspin * 88.0f * dt;
    P.bspin *= (1.0f - dt * 0.65f);
    P.bx += P.bvx * dt;
    P.by += P.bvy * dt;

    /* Flash retro dashed center net as ball crosses! */
    if ((prev_y < COURT_H * 0.5f && P.by >= COURT_H * 0.5f) ||
        (prev_y > COURT_H * 0.5f && P.by <= COURT_H * 0.5f)) {
        P.net_flash = 0.14f;
    }

    /* Left & right rail collisions */
    if (P.bx < BALL_R) {
        P.bx = BALL_R;
        P.bvx = fabsf(P.bvx) * 0.98f;
        P.bspin *= -0.5f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 10, 5, 45.0f);
        emit_sfx(SFX_WALL);
    } else if (P.bx > COURT_W - BALL_R) {
        P.bx = COURT_W - BALL_R;
        P.bvx = -fabsf(P.bvx) * 0.98f;
        P.bspin *= -0.5f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 10, 5, 45.0f);
        emit_sfx(SFX_WALL);
    }

    /* Bottom paddle (P1) strike check */
    float p1_y = (float)COURT_H - 11.0f;
    float half_w = PAD_W * 0.5f + BALL_R;
    if (P.bvy > 0 && P.by + BALL_R >= p1_y - PAD_H * 0.5f && P.by - BALL_R <= p1_y + PAD_H * 0.5f + 4.0f) {
        if (fabsf(P.bx - P.p1_x) <= half_w) {
            P.by = p1_y - PAD_H * 0.5f - BALL_R;
            P.rally++;
            if (P.rally > P.best_match_rally) P.best_match_rally = P.rally;
            if (P.p1_charge < 3) P.p1_charge++;

            float rel = clampf((P.bx - P.p1_x) / (PAD_W * 0.5f), -1.0f, 1.0f);
            float spd = sqrtf(P.bvx * P.bvx + P.bvy * P.bvy);
            spd = clampf(spd * 1.055f + 4.0f, 105.0f, 235.0f);

            bool smash = (P.p1_charge >= 3 && P.p1_smash_win > 0);
            if (smash) {
                P.p1_charge = 0;
                P.p1_smash_win = 0;
                P.ball_fire = true;
                spd = clampf(spd * 1.38f, 195.0f, 275.0f);
                P.shake_t = 0.22f;
                pong_set_banner("FIRE SMASH!!", 0.75f);
                pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 12, 16, 95.0f);
                emit_sfx(SFX_SMASH);
            } else {
                P.ball_fire = false;
                float spin = clampf(P.p1_vx / 135.0f, -1.0f, 1.0f);
                P.bspin = spin;
                pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, (fabsf(spin) > 0.45f) ? 14 : 11, 7, 55.0f);
                emit_sfx((fabsf(spin) > 0.55f) ? SFX_SPIN : SFX_PING);
            }
            float ang = rel * 1.02f;
            P.bvx = sinf(ang) * spd;
            P.bvy = -cosf(ang) * spd;
            P.p1_hit_fx = 0.18f;
        }
    }

    /* Top paddle (P2 / CPU) strike check */
    float p2_y = 11.0f;
    if (P.bvy < 0 && P.by - BALL_R <= p2_y + PAD_H * 0.5f && P.by + BALL_R >= p2_y - PAD_H * 0.5f - 4.0f) {
        if (fabsf(P.bx - P.p2_x) <= half_w) {
            P.by = p2_y + PAD_H * 0.5f + BALL_R;
            P.rally++;
            if (P.rally > P.best_match_rally) P.best_match_rally = P.rally;
            if (P.p2_charge < 3) P.p2_charge++;

            float rel = clampf((P.bx - P.p2_x) / (PAD_W * 0.5f), -1.0f, 1.0f);
            float spd = sqrtf(P.bvx * P.bvx + P.bvy * P.bvy);
            spd = clampf(spd * 1.055f + 4.0f, 105.0f, 235.0f);

            bool smash = (P.p2_charge >= 3 && P.p2_smash_win > 0);
            if (smash) {
                P.p2_charge = 0;
                P.p2_smash_win = 0;
                P.ball_fire = true;
                spd = clampf(spd * 1.38f, 195.0f, 275.0f);
                P.shake_t = 0.22f;
                pong_set_banner("P2 SMASH!!", 0.75f);
                pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 12, 16, 95.0f);
                emit_sfx(SFX_SMASH);
            } else {
                P.ball_fire = false;
                P.bspin = clampf(P.p2_vx / 135.0f, -1.0f, 1.0f);
                pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + P.by, 13, 7, 55.0f);
                emit_sfx(SFX_PONG);
            }
            float ang = rel * 1.02f;
            P.bvx = sinf(ang) * spd;
            P.bvy = cosf(ang) * spd;
            P.p2_hit_fx = 0.18f;
        }
    }

    /* Scoring past top or bottom baseline */
    if (P.by < -BALL_R) {
        /* P1 scores! */
        P.score_p1++;
        P.score_flash_t = 0.50f;
        P.shake_t = 0.18f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + 2, 11, 18, 80.0f);
        emit_sfx(SFX_SCORE);
        if (P.score_p1 >= P.win_pts) {
            record_match_end(0);
        } else {
            pong_set_banner((P.score_p1 == P.win_pts - 1) ? "MATCH POINT!" : "P1 POINT!", 0.9f);
            reset_ball_for_serve(1);
        }
    } else if (P.by > COURT_H + BALL_R) {
        /* P2 / CPU scores! */
        P.score_p2++;
        P.score_flash_t = 0.50f;
        P.shake_t = 0.18f;
        pong_spawn_sparks(COURT_X0 + P.bx, COURT_Y0 + COURT_H - 2, 13, 18, 80.0f);
        emit_sfx(SFX_LOSE_PT);
        if (P.score_p2 >= P.win_pts) {
            record_match_end(1);
        } else {
            pong_set_banner((P.score_p2 == P.win_pts - 1) ? "MATCH POINT!" : (P.mode == MODE_1P ? "CPU POINT!" : "P2 POINT!"), 0.9f);
            reset_ball_for_serve(0);
        }
    }
}

/* ------------------------------------------------------------------ Input & Menus */

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int next = (s_qh + 1) % EV_QSIZE;
    if (next != s_qt) {
        s_q[s_qh] = *e;
        s_qh = next;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool ev_pop(game_ev_t *out)
{
    bool ok = false;
    plat_lock();
    if (s_qt != s_qh) {
        *out = s_q[s_qt];
        s_qt = (s_qt + 1) % EV_QSIZE;
        ok = true;
    }
    plat_unlock();
    return ok;
}

static void handle_title_tap(float x, float y)
{
    if (y >= 86 && y < 116 && x >= 44 && x <= 188) {
        /* 1P ARCADE */
        mp_stop();
        plat_sfx(SFX_TAP);
        pong_start_match(MODE_1P);
    } else if (y >= 116 && y < 146 && x >= 44 && x <= 188) {
        /* 2P BLE WIRELESS DUEL */
        plat_sfx(SFX_TAP);
        P.mode = MODE_2P_BLE;
        P.st = ST_LOBBY;
        mp_start_auto();
    } else if (y >= 146 && y < 174 && x >= 44 && x <= 188) {
        /* 2P TABLETOP (same watch!) */
        mp_stop();
        plat_sfx(SFX_TAP);
        pong_start_match(MODE_2P_LOCAL);
    } else if (y >= 174 && y <= 204 && x >= 44 && x < 116) {
        /* Cycle AI difficulty */
        P.save.diff = (uint8_t)((P.save.diff + 1) % 3);
        pong_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 174 && y <= 204 && x >= 116 && x <= 188) {
        /* Cycle Retro Court Theme */
        P.save.theme = (uint8_t)((P.save.theme + 1) % 3);
        draw_rebuild_palette();
        pong_save_persist();
        plat_sfx(SFX_TAP);
    }
}

static void handle_lobby_tap(float x, float y)
{
    (void)x;
    if (y >= 156 && y <= 192) {
        mp_stop();
        P.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_pause_tap(float x, float y)
{
    if (x < 48 || x > 184) { P.st = ST_PLAY; P.gyro_need_zero = true; plat_sfx(SFX_TAP); return; }
    if (y >= 60 && y < 82) {
        P.st = ST_PLAY;
        P.gyro_need_zero = true;
        plat_sfx(SFX_TAP);
    } else if (y >= 82 && y < 104) {
        P.save.theme = (uint8_t)((P.save.theme + 1) % 3);
        draw_rebuild_palette();
        pong_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 104 && y < 126) {
        P.save.gyro_on ^= 1;
        P.gyro_need_zero = true;
        pong_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 126 && y < 148) {
        P.save.sound_mode = (uint8_t)((P.save.sound_mode + 1) % 3);
        plat_set_volume_mode(P.save.sound_mode);
        pong_save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 148 && y < 170) {
        if (P.mode == MODE_2P_BLE) {
            mp_stop();
            P.st = ST_TITLE;
        } else {
            pong_start_match(P.mode);
        }
        plat_sfx(SFX_TAP);
    } else if (y >= 170 && y < 198) {
        mp_stop();
        pong_save_persist();
        plat_open_library();
    }
}

static void handle_gameover_tap(float x, float y)
{
    (void)x;
    if (y >= 130 && y <= 162) {
        plat_sfx(SFX_TAP);
        if (P.mode == MODE_2P_BLE) {
            mp_send_rematch();
            if (P.mp_is_host && P.mp_rematch_peer) {
                P.mp_rematch_me = P.mp_rematch_peer = false;
                pong_start_match(MODE_2P_BLE);
                mp_send_match_start(P.win_pts, P.save.theme);
            } else {
                pong_set_banner("WAITING FOR P2...", 2.5f);
            }
        } else {
            pong_start_match(P.mode);
        }
    } else if (y >= 166 && y <= 198) {
        mp_stop();
        P.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_event(const game_ev_t *e)
{
    switch (e->type) {
    case EV_PWR_HOLD:
        mp_stop();
        pong_save_persist();
        plat_power_off();
        return;

    case EV_PWR_TAP:
        if (P.st == ST_PLAY) { P.st = ST_PAUSE; plat_sfx(SFX_TAP); }
        else if (P.st == ST_PAUSE) { P.st = ST_PLAY; P.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        else if (P.st == ST_LOBBY) { mp_stop(); P.st = ST_TITLE; plat_sfx(SFX_TAP); }
        else if (P.st == ST_GAMEOVER) { mp_stop(); P.st = ST_TITLE; plat_sfx(SFX_TAP); }
        else if (P.st == ST_TITLE) {
            P.save.theme = (uint8_t)((P.save.theme + 1) % 3);
            draw_rebuild_palette();
            pong_save_persist();
            plat_sfx(SFX_TAP);
        }
        return;

    case EV_BOOT_DOWN:
        P.boot_down = true;
        if (P.st == ST_TITLE) { plat_sfx(SFX_TAP); pong_start_match(MODE_1P); }
        else if (P.st == ST_PLAY) trigger_smash_window(0);
        else if (P.st == ST_PAUSE) { P.st = ST_PLAY; P.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        else if (P.st == ST_GAMEOVER) handle_gameover_tap(LC, 146);
        return;

    case EV_BOOT_UP:
        P.boot_down = false;
        return;

    case EV_TOUCH_DOWN:
        P.t_down = true;
        P.t_x = e->x;
        P.t_y = e->y;
        P.t_start_y = e->y;
        P.t_top_half = (e->y < (float)LC);
        if (P.st == ST_PLAY && P.serving) {
            if (P.mode != MODE_2P_BLE || P.mp_is_host) {
                if ((P.serve_who == 0 && !P.t_top_half) || (P.serve_who == 1 && P.t_top_half && P.mode == MODE_2P_LOCAL))
                    launch_serve();
            }
        }
        return;

    case EV_TOUCH_MOVE:
        if (!P.t_down) return;
        if (P.st == ST_PLAY) {
            /* Quick upward swipe on bottom half -> SMASH! (or downward swipe on top half in 2P Tabletop!) */
            if (!P.t_top_half && (P.t_start_y - e->y) > 22.0f) {
                trigger_smash_window(0);
                P.t_start_y = e->y;
            } else if (P.mode == MODE_2P_LOCAL && P.t_top_half && (e->y - P.t_start_y) > 22.0f) {
                trigger_smash_window(1);
                P.t_start_y = e->y;
            }
        }
        P.t_x = e->x;
        P.t_y = e->y;
        return;

    case EV_TOUCH_UP:
        if (!P.t_down) return;
        P.t_down = false;
        if (P.st == ST_TITLE) handle_title_tap(e->x, e->y);
        else if (P.st == ST_LOBBY) handle_lobby_tap(e->x, e->y);
        else if (P.st == ST_PAUSE) handle_pause_tap(e->x, e->y);
        else if (P.st == ST_GAMEOVER) handle_gameover_tap(e->x, e->y);
        return;

    case EV_SET:
        switch (e->a) {
        case SET_MODE:
            if (e->b == MODE_2P_BLE) { P.mode = MODE_2P_BLE; P.st = ST_LOBBY; mp_start_auto(); }
            else pong_start_match((pmode_t)(e->b % 3));
            break;
        case SET_DIFF:     P.save.diff = (uint8_t)(e->b % 3); break;
        case SET_THEME:    P.save.theme = (uint8_t)(e->b % 3); draw_rebuild_palette(); break;
        case SET_SOUND:    P.save.sound_mode = (uint8_t)(e->b % 3); plat_set_volume_mode(P.save.sound_mode); break;
        case SET_GYRO:     P.save.gyro_on = e->b ? 1 : 0; P.gyro_need_zero = true; break;
        case SET_SCORE_P1: P.score_p1 = (uint8_t)e->b; break;
        case SET_SCORE_P2: P.score_p2 = (uint8_t)e->b; break;
        case SET_SMASH:    P.p1_charge = 3; P.p1_smash_win = 1.0f; break;
        }
        return;
    }
}

/* ------------------------------------------------------------------ Lifecycle & Tick */

void game_init(void)
{
    memset(&P, 0, sizeof(P));

    pong_save_t loaded = {0};
    if (plat_load(&loaded, sizeof(loaded)) == sizeof(loaded) && loaded.magic == SAVE_MAGIC) {
        P.save = loaded;
        if (P.save.diff > 2) P.save.diff = 1;
        if (P.save.theme > 2) P.save.theme = 0;
        if (P.save.sound_mode > 2) P.save.sound_mode = 2;
    } else {
        P.save.magic = SAVE_MAGIC;
        P.save.diff = DIFF_PRO;
        P.save.theme = THEME_CRT;
        P.save.sound_mode = 2; /* Full retro audio */
        P.save.gyro_on = 1;    /* Auto-zeroed gyro paddle control ON by default! */
    }
    plat_set_volume_mode(P.save.sound_mode);
    draw_init();

    P.st = ST_TITLE;
    P.mode = MODE_1P;
    P.p1_x = P.p2_x = (float)COURT_W * 0.5f;
    P.bx = (float)COURT_W * 0.5f;
    P.by = (float)COURT_H * 0.5f;
    P.bvx = 92.0f;
    P.bvy = 108.0f;
    P.gyro_need_zero = true;
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    P.t = t;
    P.dt = dt = clampf(dt, 0.001f, 0.05f);

    game_ev_t ev;
    while (ev_pop(&ev)) handle_event(&ev);

    /* Decay timers & sparks */
    if (P.p1_smash_win > 0) P.p1_smash_win = fmaxf(0, P.p1_smash_win - dt);
    if (P.p2_smash_win > 0) P.p2_smash_win = fmaxf(0, P.p2_smash_win - dt);
    if (P.p1_hit_fx > 0) P.p1_hit_fx = fmaxf(0, P.p1_hit_fx - dt);
    if (P.p2_hit_fx > 0) P.p2_hit_fx = fmaxf(0, P.p2_hit_fx - dt);
    if (P.net_flash > 0) P.net_flash = fmaxf(0, P.net_flash - dt);
    if (P.shake_t > 0) P.shake_t = fmaxf(0, P.shake_t - dt);
    if (P.score_flash_t > 0) P.score_flash_t = fmaxf(0, P.score_flash_t - dt);
    if (P.banner_t > 0) P.banner_t = fmaxf(0, P.banner_t - dt);

    for (int i = 0; i < MAX_PARTS; i++) {
        if (P.parts[i].life > 0) {
            P.parts[i].x += P.parts[i].vx * dt;
            P.parts[i].y += P.parts[i].vy * dt;
            P.parts[i].life -= dt;
        }
    }

    mp_tick(dt);

    /* Animated attract-mode background rally on Title / Lobby screens! */
    if (P.st == ST_TITLE || P.st == ST_LOBBY) {
        P.trail[P.trail_head] = (trail_t){P.bx, P.by, 0};
        P.trail_head = (P.trail_head + 1) % TRAIL_N;
        P.bx += P.bvx * dt;
        P.by += P.bvy * dt;
        if (P.bx < BALL_R) { P.bx = BALL_R; P.bvx = fabsf(P.bvx); }
        if (P.bx > COURT_W - BALL_R) { P.bx = COURT_W - BALL_R; P.bvx = -fabsf(P.bvx); }
        if (P.by < 18.0f) { P.by = 18.0f; P.bvy = fabsf(P.bvy); }
        if (P.by > COURT_H - 18.0f) { P.by = COURT_H - 18.0f; P.bvy = -fabsf(P.bvy); }
        float hw = PAD_W * 0.5f + 2.0f;
        P.p1_x = clampf(P.p1_x + (P.bx - P.p1_x) * fminf(1.0f, dt * 8.0f), hw, COURT_W - hw);
        P.p2_x = clampf(P.p2_x + (P.bx - P.p2_x) * fminf(1.0f, dt * 8.0f), hw, COURT_W - hw);
        return;
    }

    if (P.st != ST_PLAY) return;

    float hw = PAD_W * 0.5f + 2.0f;

    /* 1. Move local bottom paddle (P1): Direct Touch Drag + Auto-Zeroed Gyro Tilt */
    float prev_p1 = P.p1_x;
    bool touch_drives_p1 = P.t_down && (P.mode != MODE_2P_LOCAL || !P.t_top_half);
    if (touch_drives_p1) {
        float tx = clampf(P.t_x - (float)COURT_X0, hw, COURT_W - hw);
        P.p1_x += (tx - P.p1_x) * fminf(1.0f, dt * 26.0f);
    } else if (P.save.gyro_on && m && m->valid) {
        if (P.gyro_need_zero) {
            P.gx0 = m->gx;
            P.gyro_need_zero = false;
        }
        float rx = m->gx - P.gx0;
        const float dead = 0.05f;
        const float full = 0.32f;
        if (fabsf(rx) > dead) {
            float sign = (rx > 0) ? 1.0f : -1.0f;
            float mag = clampf((fabsf(rx) - dead) / (full - dead), 0.0f, 1.0f);
            float spd = 95.0f + mag * 195.0f;
            P.p1_x = clampf(P.p1_x + sign * spd * dt, hw, COURT_W - hw);
        }
    }
    P.p1_vx = (P.p1_x - prev_p1) / dt;

    /* 2. Move top opponent paddle (P2 / AI / BLE Peer) */
    if (P.mode == MODE_1P) {
        update_ai_paddle(dt);
    } else if (P.mode == MODE_2P_LOCAL) {
        float prev_p2 = P.p2_x;
        if (P.t_down && P.t_top_half) {
            float tx = clampf(P.t_x - (float)COURT_X0, hw, COURT_W - hw);
            P.p2_x += (tx - P.p2_x) * fminf(1.0f, dt * 26.0f);
        }
        P.p2_vx = (P.p2_x - prev_p2) / dt;
    } else if (P.mode == MODE_2P_BLE) {
        float tx = clampf(P.p2_target_x, hw, COURT_W - hw);
        P.p2_x += (tx - P.p2_x) * fminf(1.0f, dt * 24.0f);
    }

    /* 3. Ball simulation: authoritative on 1P, 2P Local, and BLE Host; smooth prediction on BLE Guest! */
    if (P.mode != MODE_2P_BLE || P.mp_is_host) {
        step_ball_physics(dt);
    } else if (!P.serving) {
        P.trail[P.trail_head] = (trail_t){P.bx, P.by, P.ball_fire ? 1 : 0};
        P.trail_head = (P.trail_head + 1) % TRAIL_N;
        P.bx = clampf(P.bx + P.bvx * dt, BALL_R, COURT_W - BALL_R);
        P.by = clampf(P.by + P.bvy * dt, 0.0f, (float)COURT_H);
    }
}

void game_frame_begin(void) { draw_prepare(); }
uint32_t game_palette_gen(void) { return P.pal_gen; }
int game_brightness(void) { return 235; }
int game_frame_ms(void) { return 16; }

void game_sound_state(game_sound_t *out)
{
    if (!out) return;
    out->title = (P.st == ST_TITLE);
    out->lobby = (P.st == ST_LOBBY);
    out->playing = (P.st == ST_PLAY);
    out->paused = (P.st == ST_PAUSE);
    out->gameover = (P.st == ST_GAMEOVER);
    out->match_point = (P.st == ST_PLAY && (P.score_p1 >= P.win_pts - 1 || P.score_p2 >= P.win_pts - 1));
    out->rally = P.rally;
    out->sound_mode = P.save.sound_mode;
}

void game_status(char *out, size_t n)
{
    static const char *const STN[5] = {"title", "lobby", "play", "pause", "gameover"};
    static const char *const MDN[3] = {"1p", "2p_ble", "2p_local"};
    static const char *const THN[3] = {"crt", "club", "synth"};
    snprintf(out, n,
             "%s mode=%s score=%u-%u/%u rally=%u best_r=%u wins=%u/%u | "
             "ball=(%.0f,%.0f) fire=%d chg=%u | theme=%s gyro=%u ble=%d host=%d rssi=%d",
             STN[P.st % 5], MDN[P.mode % 3], (unsigned)P.score_p1, (unsigned)P.score_p2,
             (unsigned)P.win_pts, (unsigned)P.rally, (unsigned)P.save.best_rally,
             (unsigned)P.save.wins_1p, (unsigned)P.save.wins_2p,
             P.bx, P.by, P.ball_fire ? 1 : 0, (unsigned)P.p1_charge,
             THN[P.save.theme % 3], (unsigned)P.save.gyro_on,
             (int)P.mp_state, P.mp_is_host ? 1 : 0, P.mp_rssi);
}

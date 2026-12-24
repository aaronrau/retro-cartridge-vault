// ACE COURT — 3D Perspective Tennis Physics, Authentic Scoring, Smart Pro AI & Native 464x464 Controls.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ac_t A;

#define SAVE_MAGIC 0x31544341u /* ACT1 */
#define QLEN       32
#define GRAVITY    2.65f

static game_ev_t s_q[QLEN];
static int s_qh, s_qt;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static uint32_t rng_next(void)
{
    uint32_t x = A.rng ? A.rng : 0xACE70001u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    A.rng = x;
    return x;
}

static float rng_f(float lo, float hi)
{
    return lo + ((float)(rng_next() & 1023u) / 1023.0f) * (hi - lo);
}

static bool hit_rect(float x, float y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* --- Low-Angle Broadcast 3D Pinhole Court Projection (Native 464x464) --- */
void ac_project(float wx, float wy, float wz, float *sx, float *sy, float *scale)
{
    float depth = AC_Y_CAM - clampf(wy, -1.35f, 1.25f);
    if (depth < 0.75f) depth = 0.75f;
    float persp = AC_D_NEAR / depth;
    float sy_g = AC_Y_HORIZ + AC_KG * persp;
    if (sx)    *sx    = (float)LC + wx * AC_HALF_W_NEAR * persp;
    if (sy)    *sy    = sy_g - wz * AC_KZ * persp;
    if (scale) *scale = persp;
}

void ac_unproject_court(float sx, float sy, float *wx, float *wy)
{
    float persp = clampf((sy - AC_Y_HORIZ) / AC_KG, AC_PERSP_FAR * 0.94f, 1.12f);
    float depth = AC_D_NEAR / persp;
    float y = clampf(AC_Y_CAM - depth, -1.05f, 1.08f);
    float x = clampf((sx - (float)LC) / (AC_HALF_W_NEAR * persp), -1.02f, 1.02f);
    if (wx) *wx = x;
    if (wy) *wy = y;
}

void ac_spawn_parts(float sx, float sy, uint8_t col, int count, float spd)
{
    for (int c = 0; c < count; c++) {
        int slot = -1;
        for (int i = 0; i < MAX_PARTS; i++) {
            if (A.parts[i].life <= 0.0f) { slot = i; break; }
        }
        if (slot < 0) slot = (int)(rng_next() % MAX_PARTS);
        float ang = rng_f(0.0f, 6.2831853f);
        float sp = spd * rng_f(0.35f, 1.0f);
        A.parts[slot] = (part_t){
            .x = sx, .y = sy,
            .vx = cosf(ang) * sp, .vy = sinf(ang) * sp,
            .life = rng_f(0.24f, 0.52f),
            .col = col,
            .sz = (uint8_t)(2 + (rng_next() & 1u)),
        };
    }
}

void ac_spawn_puff(float wx, float wy, uint8_t col)
{
    int slot = 0;
    for (int i = 0; i < MAX_PUFFS; i++) {
        if (A.puffs[i].life <= 0.0f) { slot = i; break; }
    }
    A.puffs[slot] = (puff_t){.x = wx, .y = wy, .life = 0.44f, .col = col};
}

void ac_set_callout(const char *main_txt, const char *sub_txt, uint8_t col, float secs)
{
    snprintf(A.callout, sizeof(A.callout), "%.21s", main_txt ? main_txt : "");
    snprintf(A.sub_call, sizeof(A.sub_call), "%.23s", sub_txt ? sub_txt : "");
    A.callout_col = col;
    A.callout_t = secs;
}

void ac_save_persist(void)
{
    A.save.magic = SAVE_MAGIC;
    plat_save(&A.save, sizeof(A.save));
}

/* Predict where the active ball will first bounce so the landing target ring is crystal clear! */
void ac_predict_landing(void)
{
    if (!A.ball.active || A.ph != PH_RALLY) {
        A.ball.land_valid = false;
        return;
    }
    float bx = A.ball.x, by = A.ball.y, bz = A.ball.z;
    float vx = A.ball.vx, vy = A.ball.vy, vz = A.ball.vz;
    const float dt = 0.025f;
    for (int step = 0; step < 90; step++) {
        vx += A.ball.spin_x * dt;
        vz -= (GRAVITY + A.ball.spin_z) * dt;
        bx += vx * dt;
        by += vy * dt;
        bz += vz * dt;
        if (bz <= 0.0f) {
            A.ball.land_x = clampf(bx, -1.15f, 1.15f);
            A.ball.land_y = clampf(by, -1.15f, 1.15f);
            A.ball.land_valid = true;
            return;
        }
    }
    A.ball.land_valid = false;
}

static void play_sfx(sfx_t s)
{
    plat_sfx(s);
    if (A.mp_active && A.mp_is_host) mp_note_sfx((uint8_t)s);
}

static int8_t stance_side_for(const player_t *p)
{
    if (p->x > 0.05f)  return  1; /* Right half of screen -> Forehand (racket on right) */
    if (p->x < -0.05f) return -1; /* Left half of screen  -> Backhand (racket on left) */
    if (A.ph == PH_RALLY && A.ball.active) return (A.ball.x >= p->x) ? 1 : -1;
    return p->swing_side ? p->swing_side : 1;
}

static float screen_x_to_court_x(float sx)
{
    /* Direct 1:1 horizontal mapping matched to the wide near strike zone (y ~ 0.78 -> 272px/unit) */
    return clampf((sx - (float)LC) / 272.0f, -0.92f, 0.92f);
}

static void setup_point(void)
{
    A.ph = PH_SERVE_WAIT;
    A.ph_t = 0.0f;
    A.rally = 0;
    A.serve_side = (uint8_t)((A.p[0].pts + A.p[1].pts) & 1u);
    float sx = (A.serve_side == 0) ? 0.36f : -0.36f;

    /* Server stands at right/left deuce/ad box; receiver stands diagonally opposite! */
    if (A.server == 0) {
        A.p[0].x = A.p[0].tx = sx;
        A.p[0].y = A.p[0].ty = 0.96f;
        A.p[1].x = A.p[1].tx = -sx * 0.85f;
        A.p[1].y = A.p[1].ty = -0.94f;
    } else {
        A.p[1].x = A.p[1].tx = -sx;
        A.p[1].y = A.p[1].ty = -0.96f;
        A.p[0].x = A.p[0].tx = sx * 0.85f;
        A.p[0].y = A.p[0].ty = 0.94f;
    }

    for (int i = 0; i < 2; i++) {
        A.p[i].vx = A.p[i].vy = 0;
        A.p[i].swing_t = 0;
        A.p[i].lunge_t = 0;
        A.p[i].swung_cmd = false;
        A.p[i].swing_side = stance_side_for(&A.p[i]);
        A.p[i].vis_side = (float)A.p[i].swing_side;
    }
    memset(&A.ball, 0, sizeof(A.ball));
    memset(A.trail, 0, sizeof(A.trail));
    A.ball.x = A.p[A.server].x + (A.server == 0 ? -0.08f : 0.08f);
    A.ball.y = A.p[A.server].y + (A.server == 0 ? -0.05f : 0.05f);
    A.ball.z = 0.16f;
    A.ball.active = true;
}

void ac_start_match(amode_t mode, uint8_t court, uint8_t diff, uint8_t p1_ch, uint8_t p2_ch)
{
    A.gyro_need_zero = true;
    A.mode = mode;
    A.court = court % COURT_COUNT;
    A.diff = diff % 3;
    A.win_games = 2;
    A.winner = -1;
    A.new_best = false;
    A.max_rally = 0;
    A.server = 0;
    A.faults = 0;
    A.crowd_cheer_t = 0;
    A.shake_t = 0;
    A.net_rip_t = 0;

    memset(A.p, 0, sizeof(A.p));
    memset(A.puffs, 0, sizeof(A.puffs));
    memset(A.parts, 0, sizeof(A.parts));
    A.p[0].ch = p1_ch % CHAR_COUNT;
    A.p[1].ch = p2_ch % CHAR_COUNT;
    if (A.p[1].ch == A.p[0].ch) A.p[1].ch = (uint8_t)((A.p[0].ch + 1) % CHAR_COUNT);

    draw_sync_court_palette();
    A.st = ST_PLAY;
    setup_point();

    static const char *const CN[3] = {"LONDON GRASS", "PARIS CLAY", "TOKYO NIGHT"};
    ac_set_callout(CN[A.court], "TAP OR BOOT TO SERVE", AC_COL_GOLD, 1.5f);
}

static void format_pt(char *out, size_t n, uint8_t p0, uint8_t p1)
{
    static const char *const T[4] = {"0", "15", "30", "40"};
    if (p0 >= 3 && p1 >= 3) {
        if (p0 == p1) snprintf(out, n, "DEUCE");
        else snprintf(out, n, p0 > p1 ? "AD - 40" : "40 - AD");
    } else {
        snprintf(out, n, "%s - %s", T[clampi(p0, 0, 3)], T[clampi(p1, 0, 3)]);
    }
}

static void award_point(int who, const char *reason)
{
    if (A.ph == PH_POINT_OVER) return;
    A.ph = PH_POINT_OVER;
    A.ph_t = 1.65f;
    A.ball.active = false;
    A.ball.land_valid = false;
    A.faults = 0;

    if (A.rally > A.max_rally) A.max_rally = A.rally;
    if (A.max_rally > A.save.best_rally) {
        A.save.best_rally = A.max_rally;
        A.new_best = true;
    }

    int other = who ^ 1;
    A.p[who].pts++;
    A.crowd_cheer_t = 1.6f;

    bool won_game = (A.p[who].pts >= 4 && (int)A.p[who].pts - (int)A.p[other].pts >= 2);
    if (won_game) {
        A.p[who].games++;
        A.p[0].pts = 0;
        A.p[1].pts = 0;
        A.server ^= 1u;

        if (A.p[who].games >= A.win_games) {
            /* Match complete! */
            if (A.mode == MODE_CUP_1P && who == 0 && A.cup_round < 2) {
                /* Advance to next Grand Slam Cup arena! */
                A.cup_round++;
                A.winner = 2; /* sentinel: advance to next cup stage after callout */
                A.ph_t = 2.1f;
                ac_set_callout("ROUND WON!", "NEXT GRAND SLAM!", AC_COL_GOLD, 2.0f);
                ac_spawn_parts(LC, 184, AC_COL_GOLD, 32, 152.0f);
                play_sfx(SFX_GAME_WIN);
                return;
            }
            A.winner = (int8_t)who;
            if (who == 0) {
                if (A.mode == MODE_BLE_2P) A.save.ble_wins++;
                else A.save.wins_1p++;
                if (A.mode == MODE_CUP_1P && A.cup_round >= 2) A.save.cups_won++;
                ac_save_persist();
                ac_spawn_parts(LC, 180, AC_COL_GOLD, 40, 164.0f);
                play_sfx(SFX_MATCH_WIN);
                ac_set_callout("MATCH POINT!", "CHAMPION!", AC_COL_GOLD, 2.0f);
            } else {
                ac_save_persist();
                play_sfx(SFX_MATCH_LOSE);
                ac_set_callout("GAME SET MATCH", A.mode == MODE_BLE_2P ? "P2 WINS!" : "RIVAL WINS", AC_COL_RED, 2.0f);
            }
            A.ph_t = 1.9f;
            return;
        }
        char sub[24];
        snprintf(sub, sizeof(sub), "GAMES %u - %u", A.p[0].games, A.p[1].games);
        ac_set_callout(who == 0 ? "GAME P1!" : "GAME P2!", sub, who == 0 ? AC_COL_GREEN : AC_COL_RED, 1.6f);
        ac_spawn_parts(LC, 192, AC_COL_GOLD, 26, 130.0f);
        play_sfx(SFX_GAME_WIN);
    } else {
        char sc[24];
        format_pt(sc, sizeof(sc), A.p[0].pts, A.p[1].pts);
        ac_set_callout(reason ? reason : (who == 0 ? "POINT P1!" : "POINT P2!"),
                       sc, who == 0 ? AC_COL_GOLD : AC_COL_RED, 1.5f);
        play_sfx(who == 0 ? SFX_POINT_WIN : SFX_POINT_LOSE);
        if (who == 0) play_sfx(SFX_CHEER);
    }
}

/* Compute clean 3D ballistic arc that reliably clears the net and lands at (tx, ty) */
static void launch_ball(int hitter, float tx, float ty, uint8_t shot, bool is_serve)
{
    ball_t *b = &A.ball;
    player_t *p = &A.p[hitter];

    /* Pro character power/spin bonuses */
    float pwr_mul = (p->ch == CHAR_BRUNO) ? 1.12f : (p->ch == CHAR_MAYA ? 1.04f : 1.00f);
    float spn_mul = (p->ch == CHAR_SORA)  ? 1.25f : 1.00f;

    float flight_t = 0.78f;
    float extra_z = 0.0f;
    float spin_x = 0.0f, spin_z = 0.0f;

    if (is_serve) {
        flight_t = (shot == SHOT_SMASH) ? 0.56f : 0.68f;
        spin_z = (shot == SHOT_SMASH) ? 0.55f : 0.25f;
    } else if (shot == SHOT_SMASH) {
        flight_t = 0.50f / pwr_mul;
        spin_z = 0.70f;
        A.shake_t = 0.18f;
    } else if (shot == SHOT_TOPSPIN) {
        flight_t = 0.66f / pwr_mul;
        spin_z = 0.62f * spn_mul;
    } else if (shot == SHOT_SLICE) {
        flight_t = 0.88f;
        spin_z = -0.35f * spn_mul;
        spin_x = ((tx - b->x) >= 0 ? 0.32f : -0.32f) * spn_mul;
    } else if (shot == SHOT_LOB) {
        flight_t = 1.24f;
        extra_z = 0.14f;
        spin_z = -0.15f;
    } else {
        flight_t = 0.78f;
        spin_z = 0.20f;
    }

    /* Rally heat slightly accelerates pace for dramatic rallies! */
    float heat = clampf(1.0f - (float)A.rally * 0.015f, 0.78f, 1.0f);
    flight_t *= heat;

    float eff_g = GRAVITY + spin_z;
    float dx = tx - b->x;
    float dy = ty - b->y;
    b->vx = (dx - 0.5f * spin_x * flight_t * flight_t) / flight_t;
    b->vy = dy / flight_t;
    /* Solve vz so ball lands cleanly at z=0 at flight_t AND clears the net! */
    float vz = (0.5f * eff_g * flight_t * flight_t - b->z) / flight_t + extra_z;
    /* Guarantee net clearance when crossing y=0 */
    if ((b->y > 0.0f && ty < 0.0f) || (b->y < 0.0f && ty > 0.0f)) {
        float t_net = -b->y / b->vy;
        if (t_net > 0.05f && t_net < flight_t) {
            float z_net = b->z + vz * t_net - 0.5f * eff_g * t_net * t_net;
            float want_z = (shot == SHOT_LOB) ? 0.52f : (NET_H + 0.095f);
            if (z_net < want_z) {
                vz += (want_z - z_net) / t_net;
            }
        }
    }

    b->vz = vz;
    b->spin_x = spin_x;
    b->spin_z = spin_z;
    b->shot_kind = shot;
    b->last_hit = (uint8_t)hitter;
    b->bounces = 0;
    b->active = true;
    b->in_air_net_ok = false;

    p->swing_t = 0.26f;
    p->swing_side = (fabsf(b->x - p->x) > 0.14f) ? ((b->x >= p->x) ? 1 : -1) : stance_side_for(p);
    p->swing_kind = shot;
    if (shot == SHOT_SMASH) p->charge = 0.0f;
    else p->charge = clampf(p->charge + 0.28f, 0.0f, 1.0f);

    float sx, sy;
    ac_project(b->x, b->y, b->z, &sx, &sy, NULL);
    ac_spawn_parts(sx, sy, (shot == SHOT_SMASH || shot == SHOT_TOPSPIN) ? AC_COL_GOLD : AC_COL_WHITE,
                   (shot == SHOT_SMASH) ? 18 : 10, (shot == SHOT_SMASH) ? 148.0f : 86.0f);
    play_sfx(shot == SHOT_SMASH ? SFX_SMASH : (shot == SHOT_LOB ? SFX_LOB : SFX_HIT));
    ac_predict_landing();
}

static void execute_serve(int srv, bool perfect)
{
    A.ph = PH_RALLY;
    A.rally = 0;
    float target_x = (A.serve_side == 0) ? rng_f(-0.62f, -0.14f) : rng_f(0.14f, 0.62f);
    if (srv == 1) target_x = -target_x;
    float target_y = (srv == 0) ? rng_f(-0.44f, -0.22f) : rng_f(0.22f, 0.44f);
    A.ball.x = A.p[srv].x;
    A.ball.y = A.p[srv].y + (srv == 0 ? -0.05f : 0.05f);
    A.ball.z = 0.36f;
    launch_ball(srv, target_x, target_y, perfect ? SHOT_SMASH : SHOT_TOPSPIN, true);
    if (perfect) ac_set_callout("ACE SERVE!", NULL, AC_COL_GOLD, 0.75f);
}

static void try_player_hit(int pidx, bool manual)
{
    if (A.ph != PH_RALLY || !A.ball.active) return;
    if (A.ball.last_hit == pidx) return;

    player_t *p = &A.p[pidx];
    ball_t *b = &A.ball;
    /* Ball must be on our half (or close to net) and coming toward us */
    if (pidx == 0 && (b->y < -0.05f || b->vy < 0.0f)) return;
    if (pidx == 1 && (b->y >  0.05f || b->vy > 0.0f)) return;

    /* Racket head is visually centered directly on p->x, so check direct distance to p->x! */
    float dx = fabsf(b->x - p->x);
    float dy = fabsf(b->y - p->y);

    if (manual) {
        if (dx > 0.44f || dy > 0.36f || b->z > 0.72f) return;
    } else if (pidx == 0) {
        /* Reliable arcade auto-return right at the visual racket strike zone (y ~ 0.64..0.98)
         * so the ball visibly flies all the way into the racket strings before launching back! */
        if (dx > 0.38f || b->y < 0.32f) return;
        bool in_zone     = (b->y >= 0.64f && dy <= 0.22f && b->z <= 0.48f && (b->bounces >= 1 || b->y >= 0.76f));
        bool save_bounce = (b->bounces >= 1 && b->vz < 0.0f && b->z <= 0.24f);
        bool at_baseline = (b->y >= 0.86f && b->z <= 0.56f);
        if (!in_zone && !save_bounce && !at_baseline) return;
    } else {
        if (dx > 0.30f || dy > 0.22f || b->z > 0.62f) return;
    }

    if (dx > 0.24f) p->lunge_t = 0.22f;

    uint8_t shot = SHOT_NORMAL;
    if (manual) {
        shot = p->req_shot;
        /* High floating ball + manual swing OR full power gauge -> GOLDEN OVERHEAD SMASH! */
        if (shot != SHOT_LOB && shot != SHOT_SLICE) {
            if (b->z > 0.27f || p->charge >= 0.85f) shot = SHOT_SMASH;
            else shot = SHOT_TOPSPIN;
        }
    } else if (p->charge >= 0.90f && b->z > 0.26f) {
        shot = SHOT_TOPSPIN;
    }

    /* Directional aim: combine player horizontal velocity + manual aim bias */
    float aim = clampf(p->req_aim + p->vx * 0.24f, -0.95f, 0.95f);
    if (fabsf(aim) < 0.12f) {
        /* Gentle cross-court auto-placement away from opponent! */
        aim = (A.p[pidx ^ 1].x > 0.0f) ? -0.58f : 0.58f;
    }

    float tx = clampf(aim * (SINGLES_X - 0.08f), -(SINGLES_X - 0.08f), SINGLES_X - 0.08f);
    float ty;
    if (shot == SHOT_LOB) {
        ty = (pidx == 0) ? rng_f(-0.92f, -0.78f) : rng_f(0.78f, 0.92f);
    } else if (shot == SHOT_SLICE) {
        ty = (pidx == 0) ? rng_f(-0.46f, -0.26f) : rng_f(0.26f, 0.46f);
    } else if (shot == SHOT_SMASH) {
        ty = (pidx == 0) ? rng_f(-0.88f, -0.62f) : rng_f(0.62f, 0.88f);
    } else {
        ty = (pidx == 0) ? rng_f(-0.82f, -0.45f) : rng_f(0.45f, 0.82f);
    }

    A.rally++;
    launch_ball(pidx, tx, ty, shot, false);
    if (pidx == 0 && shot == SHOT_SMASH) ac_set_callout("SMASH!!", NULL, AC_COL_GOLD, 0.65f);
    else if (pidx == 0 && shot == SHOT_LOB) ac_set_callout("LOB!", NULL, AC_COL_CYAN, 0.55f);
}

static void update_ai_opponent(float dt)
{
    player_t *ai = &A.p[1];
    float spd_tbl[3] = {1.15f, 1.55f, 1.98f};
    float spd = spd_tbl[A.diff % 3];
    if (ai->ch == CHAR_MAYA) spd *= 1.08f;

    if (A.ph == PH_SERVE_WAIT && A.server == 1) {
        if (A.ph_t > 0.85f) {
            A.ph = PH_SERVE_TOSS;
            A.ph_t = 0;
            A.ball.vz = 1.25f;
            play_sfx(SFX_TOSS);
        }
        return;
    }
    if (A.ph == PH_SERVE_TOSS && A.server == 1) {
        if (A.ph_t > 0.42f) {
            execute_serve(1, A.diff >= 2 && (rng_next() & 3u) == 0);
        }
        return;
    }

    /* Chase predicted landing point when ball heads toward AI, else recover center */
    float want_x = 0.0f, want_y = -0.82f;
    if (A.ph == PH_RALLY && A.ball.vy < 0.0f) {
        want_x = A.ball.land_valid ? A.ball.land_x : A.ball.x;
        want_y = A.ball.land_valid ? clampf(A.ball.land_y - 0.06f, -1.02f, -0.25f) : -0.78f;
        /* Rookie AI reacts with slight lag on sharp wide shots */
        if (A.diff == 0) want_x *= 0.86f;
    }
    want_x = clampf(want_x, -0.96f, 0.96f);

    float dx = want_x - ai->x, dy = want_y - ai->y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d > 0.02f) {
        float mv = fminf(d, spd * dt);
        ai->vx = (dx / d) * (mv / dt);
        ai->vy = (dy / d) * (mv / dt);
        ai->x += dx / d * mv;
        ai->y += dy / d * mv;
        ai->anim += mv * 9.0f;
    } else {
        ai->vx = ai->vy = 0;
    }

    /* Swing cleanly when ball reaches AI strike zone */
    if (A.ph == PH_RALLY && A.ball.last_hit == 0 && A.ball.vy < 0.0f) {
        if (fabsf(A.ball.x - ai->x) < 0.26f && fabsf(A.ball.y - ai->y) < 0.20f) {
            /* Pick smart shot (lob if P1 rushed net, topspin/slice otherwise) */
            if (A.p[0].y < 0.45f && A.diff >= 1) ai->req_shot = SHOT_LOB;
            else if (A.ball.z > 0.30f && A.diff >= 1) ai->req_shot = SHOT_SMASH;
            else ai->req_shot = (A.diff >= 1) ? SHOT_TOPSPIN : SHOT_NORMAL;
            ai->req_aim = (A.p[0].x > 0.0f) ? rng_f(-0.85f, -0.25f) : rng_f(0.25f, 0.85f);
            try_player_hit(1, true);
        }
    }
}

static void step_ball_physics(float dt)
{
    ball_t *b = &A.ball;
    if (!b->active) return;

    if (A.ph == PH_SERVE_WAIT) {
        player_t *s = &A.p[A.server];
        b->x = s->x + (A.server == 0 ? -0.08f : 0.08f);
        b->y = s->y + (A.server == 0 ? -0.05f : 0.05f);
        b->z = 0.16f + fabsf(sinf(A.t * 4.5f)) * 0.03f;
        return;
    }
    if (A.ph == PH_SERVE_TOSS) {
        b->vz -= GRAVITY * dt;
        b->z += b->vz * dt;
        if (b->z <= 0.18f && b->vz < 0.0f) {
            /* Auto-strike clean serve on descent so player never gets stuck! */
            execute_serve(A.server, false);
        }
        return;
    }
    if (A.ph != PH_RALLY) return;

    float prev_y = b->y;
    b->vx += b->spin_x * dt;
    b->vz -= (GRAVITY + b->spin_z) * dt;
    b->x += b->vx * dt;
    b->y += b->vy * dt;
    b->z += b->vz * dt;

    /* Record 3D motion ribbon sample */
    float tlife = (b->shot_kind == SHOT_SMASH) ? 0.32f : ((b->shot_kind == SHOT_LOB) ? 0.30f : 0.24f);
    uint8_t tcol = (b->shot_kind == SHOT_SMASH) ? AC_COL_ORANGE :
                   (b->shot_kind == SHOT_TOPSPIN ? AC_COL_GOLD :
                   (b->shot_kind == SHOT_LOB || b->shot_kind == SHOT_SLICE ? AC_COL_CYAN : AC_COL_BALL));
    A.trail[A.trail_head] = (trail_t){
        .x = b->x, .y = b->y, .z = b->z,
        .col = tcol,
        .life = tlife,
        .max_life = tlife,
    };
    A.trail_head = (A.trail_head + 1) % MAX_TRAIL;

    /* Net crossing check (y = 0) */
    if ((prev_y > 0.0f && b->y <= 0.0f) || (prev_y < 0.0f && b->y >= 0.0f)) {
        if (b->z < NET_H - 0.025f) {
            A.net_rip_t = 0.45f;
            play_sfx(SFX_NET);
            award_point(b->last_hit ^ 1, "NET!");
            return;
        } else if (b->z < NET_H + 0.020f) {
            /* Dramatic net-cord clip that dribbles over! */
            A.net_rip_t = 0.35f;
            b->vy *= 0.65f;
            b->vz = 0.42f;
            play_sfx(SFX_NET);
            ac_set_callout("NET CORD!", NULL, AC_COL_CYAN, 0.7f);
            ac_predict_landing();
        }
    }

    /* Ground bounce physics (distinct per Grand Slam surface!) */
    if (b->z <= 0.0f && b->vz < 0.0f) {
        b->z = 0.0f;
        float e_z  = (A.court == COURT_CLAY) ? 0.80f : (A.court == COURT_GRASS ? 0.68f : 0.74f);
        float e_xy = (A.court == COURT_CLAY) ? 0.84f : (A.court == COURT_GRASS ? 0.96f : 0.91f);
        b->vz = -b->vz * e_z;
        b->vx *= e_xy;
        b->vy *= e_xy;
        b->spin_z *= 0.4f;
        b->bounces++;

        uint8_t pcol = (A.court == COURT_CLAY) ? AC_COL_CLAY : AC_COL_WHITE;
        ac_spawn_puff(b->x, b->y, pcol);
        play_sfx(SFX_BOUNCE);

        /* Check IN vs OUT on first bounce */
        if (b->bounces == 1) {
            bool on_own_half = (b->last_hit == 0 && b->y > 0.02f) || (b->last_hit == 1 && b->y < -0.02f);
            bool out_wide = (fabsf(b->x) > SINGLES_X + 0.045f) || (fabsf(b->y) > 1.04f);
            if (on_own_half || out_wide) {
                award_point(b->last_hit ^ 1, "OUT!");
                return;
            }
        } else if (b->bounces >= 2) {
            /* Double bounce = Clean Winner or Ace! */
            award_point(b->last_hit, A.rally == 0 ? "ACE!!" : "WINNER!");
            return;
        }
        ac_predict_landing();
    }

    /* Far out of stadium bounds */
    if (fabsf(b->x) > 1.55f || fabsf(b->y) > 1.55f) {
        if (b->bounces == 0) award_point(b->last_hit ^ 1, "OUT!");
        else award_point(b->last_hit, A.rally == 0 ? "ACE!!" : "WINNER!");
    }
}

static void handle_title_tap(float x, float y)
{
    if (hit_rect(x, y, 84, 228, 296, 48)) {
        /* 1P GRAND SLAM CUP */
        plat_sfx(SFX_TAP);
        mp_stop();
        A.cup_round = 0;
        ac_start_match(MODE_CUP_1P, A.court, A.diff, A.save.ch, (uint8_t)((A.save.ch + 1) % CHAR_COUNT));
    } else if (hit_rect(x, y, 72, 286, 154, 46)) {
        /* 2P BLE MULTIPLAYER */
        plat_sfx(SFX_TAP);
        A.st = ST_LOBBY;
        mp_start_auto();
    } else if (hit_rect(x, y, 238, 286, 154, 46)) {
        /* 2P TABLETOP (Same Watch!) */
        plat_sfx(SFX_TAP);
        mp_stop();
        ac_start_match(MODE_TABLETOP_2P, A.court, A.diff, A.save.ch, (uint8_t)((A.save.ch + 2) % CHAR_COUNT));
    } else if (hit_rect(x, y, 84, 344, 144, 40)) {
        /* Cycle Court Surface */
        A.court = (uint8_t)((A.court + 1) % COURT_COUNT);
        A.save.court = A.court;
        draw_sync_court_palette();
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 236, 344, 144, 40)) {
        /* Cycle Pro Character */
        A.save.ch = (uint8_t)((A.save.ch + 1) % CHAR_COUNT);
        ac_save_persist();
        plat_sfx(SFX_TAP);
    }
}

static void handle_lobby_tap(float x, float y)
{
    if (hit_rect(x, y, 88, 224, 288, 42)) {
        A.court = (uint8_t)((A.court + 1) % COURT_COUNT);
        A.save.court = A.court;
        draw_sync_court_palette();
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 88, 274, 288, 42)) {
        A.save.ch = (uint8_t)((A.save.ch + 1) % CHAR_COUNT);
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 72, 326, 100, 40)) {
        mp_start_auto();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 182, 326, 100, 40)) {
        mp_start_role(true);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 292, 326, 100, 40)) {
        mp_start_role(false);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 156, 378, 152, 38)) {
        mp_stop();
        A.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_pause_tap(float x, float y)
{
    if (hit_rect(x, y, 104, 108, 256, 42)) {
        A.st = ST_PLAY;
        A.gyro_need_zero = true;
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 92, 160, 280, 40)) {
        A.court = (uint8_t)((A.court + 1) % COURT_COUNT);
        A.save.court = A.court;
        draw_sync_court_palette();
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 92, 210, 134, 40)) {
        A.diff = (uint8_t)((A.diff + 1) % 3);
        A.save.diff = A.diff;
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 238, 210, 134, 40)) {
        A.save.sound_mode = (uint8_t)((A.save.sound_mode + 1) % 3);
        plat_set_volume_mode(A.save.sound_mode);
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 92, 260, 134, 40)) {
        A.save.gyro_on ^= 1u;
        A.gyro_need_zero = true;
        ac_save_persist();
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 238, 260, 134, 40)) {
        A.gyro_need_zero = true;
        ac_set_callout("TILT ZEROED", NULL, AC_COL_CYAN, 0.8f);
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 96, 312, 132, 40)) {
        plat_sfx(SFX_TAP);
        ac_start_match(A.mode, A.court, A.diff, A.p[0].ch, A.p[1].ch);
    } else if (hit_rect(x, y, 236, 312, 132, 40)) {
        mp_stop();
        A.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    } else if (hit_rect(x, y, 124, 366, 216, 40)) {
        ac_save_persist();
        plat_open_library();
    }
}

static void handle_gameover_tap(float x, float y)
{
    if (hit_rect(x, y, 92, 312, 134, 48)) {
        plat_sfx(SFX_TAP);
        if (A.mode == MODE_BLE_2P) {
            mp_send_rematch();
            ac_set_callout("REMATCH SENT!", "WAITING PEER...", AC_COL_CYAN, 2.0f);
        } else {
            A.cup_round = 0;
            ac_start_match(A.mode, A.court, A.diff, A.p[0].ch, A.p[1].ch);
        }
    } else if (hit_rect(x, y, 238, 312, 134, 48)) {
        mp_stop();
        A.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void trigger_local_swing(uint8_t shot, float aim)
{
    if (A.st != ST_PLAY) return;
    if (A.ph == PH_SERVE_WAIT && A.server == 0) {
        if (A.mp_active && !A.mp_is_host) {
            A.p[0].swung_cmd = true;
            return;
        }
        A.ph = PH_SERVE_TOSS;
        A.ph_t = 0.0f;
        A.ball.vz = 1.28f;
        play_sfx(SFX_TOSS);
        return;
    }
    if (A.ph == PH_SERVE_TOSS && A.server == 0) {
        if (A.mp_active && !A.mp_is_host) {
            A.p[0].swung_cmd = true;
            return;
        }
        bool perf = (A.ball.z > 0.30f);
        execute_serve(0, perf);
        return;
    }
    A.p[0].swung_cmd = true;
    A.p[0].req_shot = shot;
    A.p[0].req_aim = clampf(aim, -1.0f, 1.0f);
    if (!A.mp_active || A.mp_is_host) {
        try_player_hit(0, true);
        if (A.p[0].swing_t <= 0.0f) {
            /* Visual practice swing if early */
            A.p[0].swing_t = 0.20f;
            A.p[0].swing_side = stance_side_for(&A.p[0]);
        }
    }
}

static void handle_set(int field, int val)
{
    switch (field) {
    case SET_MODE:
        if (val == 0) { mp_stop(); ac_start_match(MODE_QUICK_1P, A.court, A.diff, A.save.ch, 1); }
        else if (val == 1) { mp_stop(); A.cup_round = 0; ac_start_match(MODE_CUP_1P, COURT_GRASS, A.diff, A.save.ch, 1); }
        else if (val == 2) { mp_stop(); ac_start_match(MODE_TABLETOP_2P, A.court, A.diff, A.save.ch, 2); }
        else if (val == 3) { A.st = ST_LOBBY; mp_start_auto(); }
        break;
    case SET_COURT:
        A.court = (uint8_t)clampi(val, 0, COURT_COUNT - 1);
        A.save.court = A.court;
        draw_sync_court_palette();
        break;
    case SET_DIFF:
        A.diff = (uint8_t)clampi(val, 0, 2);
        A.save.diff = A.diff;
        break;
    case SET_CHAR:
        A.save.ch = (uint8_t)clampi(val, 0, CHAR_COUNT - 1);
        A.p[0].ch = A.save.ch;
        break;
    case SET_SOUND:
        A.save.sound_mode = (uint8_t)clampi(val, 0, 2);
        plat_set_volume_mode(A.save.sound_mode);
        break;
    case SET_GYRO:
        A.save.gyro_on = val ? 1 : 0;
        A.gyro_need_zero = true;
        break;
    case SET_POINT:
        if (A.st == ST_PLAY) award_point(val ? 1 : 0, val ? "P2 WINNER!" : "ACE WINNER!");
        break;
    default:
        break;
    }
}

static void process_events(void)
{
    while (1) {
        game_ev_t ev;
        bool has = false;
        plat_lock();
        if (s_qh != s_qt) {
            ev = s_q[s_qh];
            s_qh = (s_qh + 1) % QLEN;
            has = true;
        }
        plat_unlock();
        if (!has) break;

        switch (ev.type) {
        case EV_SET:
            handle_set(ev.a, ev.b);
            break;
        case EV_PWR_HOLD:
            ac_save_persist();
            plat_power_off();
            break;
        case EV_PWR_TAP:
            if (A.st == ST_PLAY) { A.st = ST_PAUSE; A.t_down = false; plat_sfx(SFX_TAP); }
            else if (A.st == ST_PAUSE) { A.st = ST_PLAY; A.gyro_need_zero = true; plat_sfx(SFX_TAP); }
            else if (A.st == ST_LOBBY) { mp_stop(); A.st = ST_TITLE; plat_sfx(SFX_TAP); }
            else if (A.st == ST_TITLE) { ac_save_persist(); plat_open_library(); }
            else if (A.st == ST_GAMEOVER) { mp_stop(); A.st = ST_TITLE; plat_sfx(SFX_TAP); }
            break;
        case EV_BOOT_DOWN:
            A.boot_down = true;
            if (A.st == ST_PLAY) {
                trigger_local_swing(SHOT_TOPSPIN, 0.0f);
            } else if (A.st == ST_TITLE) {
                plat_sfx(SFX_TAP);
                A.cup_round = 0;
                ac_start_match(MODE_CUP_1P, A.court, A.diff, A.save.ch, (uint8_t)((A.save.ch + 1) % CHAR_COUNT));
            } else if (A.st == ST_GAMEOVER) {
                handle_gameover_tap(160, 336);
            }
            break;
        case EV_BOOT_UP:
            A.boot_down = false;
            break;
        case EV_TOUCH_DOWN:
            A.t_down = true;
            A.t_x0 = A.t_x = ev.x;
            A.t_y0 = A.t_y = ev.y;
            A.t_down_t = A.t;
            A.t_swiped = false;
            if (A.st == ST_TITLE) handle_title_tap(ev.x, ev.y);
            else if (A.st == ST_LOBBY) handle_lobby_tap(ev.x, ev.y);
            else if (A.st == ST_PAUSE) handle_pause_tap(ev.x, ev.y);
            else if (A.st == ST_GAMEOVER) handle_gameover_tap(ev.x, ev.y);
            else if (A.st == ST_PLAY) {
                if (A.mode == MODE_TABLETOP_2P && ev.y < AC_SY_NET) {
                    /* Top player (P2) direct touch in Tabletop mode! */
                    float wx, wy;
                    ac_unproject_court(ev.x, ev.y, &wx, &wy);
                    A.p[1].tx = clampf(wx, -0.96f, 0.96f);
                    A.p[1].ty = clampf(wy, -1.04f, -0.25f);
                    if (A.ph == PH_SERVE_WAIT && A.server == 1) execute_serve(1, false);
                    else { A.p[1].req_shot = SHOT_TOPSPIN; A.p[1].req_aim = 0; try_player_hit(1, true); }
                } else {
                    /* Bottom player (P1): direct 1:1 horizontal tracking to touch X! */
                    A.p[0].tx = screen_x_to_court_x(ev.x);
                }
            }
            break;
        case EV_TOUCH_MOVE:
            A.t_x = ev.x; A.t_y = ev.y;
            if (A.st == ST_PLAY && A.t_down) {
                if (A.mode == MODE_TABLETOP_2P && ev.y < AC_SY_NET) {
                    float wx, wy;
                    ac_unproject_court(ev.x, ev.y, &wx, &wy);
                    A.p[1].tx = clampf(wx, -0.96f, 0.96f);
                    A.p[1].ty = clampf(wy, -1.04f, -0.25f);
                } else {
                    float ddx = ev.x - A.t_x0, ddy = ev.y - A.t_y0;
                    if (!A.t_swiped && (A.t - A.t_down_t) < 0.28f && fabsf(ddy) > 48.0f && fabsf(ddy) > fabsf(ddx) * 1.25f) {
                        A.t_swiped = true;
                        float aim = clampf(ddx / 88.0f, -0.95f, 0.95f);
                        trigger_local_swing(ddy < 0 ? SHOT_TOPSPIN : SHOT_LOB, aim);
                    } else {
                        A.p[0].tx = screen_x_to_court_x(ev.x);
                    }
                }
            }
            break;
        case EV_TOUCH_UP:
            if (A.st == ST_PLAY && A.t_down && !A.t_swiped && (A.t - A.t_down_t) < 0.28f) {
                float ddx = ev.x - A.t_x0, ddy = ev.y - A.t_y0;
                float tap_r2 = (A.ph == PH_SERVE_WAIT || A.ph == PH_SERVE_TOSS) ? 1600.0f : 784.0f;
                if (ddx * ddx + ddy * ddy < tap_r2 && !(A.mode == MODE_TABLETOP_2P && ev.y < AC_SY_NET)) {
                    float aim = clampf((ev.x - (float)LC) / 144.0f, -0.85f, 0.85f);
                    trigger_local_swing(SHOT_TOPSPIN, aim);
                }
            }
            A.t_down = false;
            A.t_swiped = false;
            break;
        default:
            break;
        }
    }
}

void game_init(void)
{
    memset(&A, 0, sizeof(A));
    A.rng = plat_rand() | 1u;

    ac_save_t tmp = {0};
    if (plat_load(&tmp, sizeof(tmp)) == sizeof(tmp) && tmp.magic == SAVE_MAGIC) {
        A.save = tmp;
    } else {
        A.save.magic = SAVE_MAGIC;
        A.save.ch = CHAR_KENJI;
        A.save.court = COURT_GRASS;
        A.save.diff = 1;
        A.save.sound_mode = 2;
        A.save.gyro_on = 1;
    }
    A.court = A.save.court % COURT_COUNT;
    A.diff  = A.save.diff % 3;
    A.win_games = 2;
    plat_set_volume_mode(A.save.sound_mode);
    A.st = ST_TITLE;
    A.gyro_need_zero = true;
    draw_init();
    draw_sync_court_palette();
}

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int next = (s_qt + 1) % QLEN;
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

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt < 0.0005f) dt = 0.0005f;
    if (dt > 0.05f) dt = 0.05f;
    A.t = t;
    A.dt = dt;

    process_events();
    mp_tick(dt);

    if (A.callout_t > 0.0f)     A.callout_t     = fmaxf(0.0f, A.callout_t - dt);
    if (A.shake_t > 0.0f)       A.shake_t       = fmaxf(0.0f, A.shake_t - dt);
    if (A.net_rip_t > 0.0f)     A.net_rip_t     = fmaxf(0.0f, A.net_rip_t - dt);
    if (A.crowd_cheer_t > 0.0f) A.crowd_cheer_t = fmaxf(0.0f, A.crowd_cheer_t - dt);

    for (int i = 0; i < MAX_TRAIL; i++) if (A.trail[i].life > 0.0f) A.trail[i].life -= dt;
    for (int i = 0; i < MAX_PUFFS; i++) if (A.puffs[i].life > 0.0f) A.puffs[i].life -= dt;
    for (int i = 0; i < MAX_PARTS; i++) {
        if (A.parts[i].life <= 0.0f) continue;
        A.parts[i].life -= dt;
        A.parts[i].x += A.parts[i].vx * dt;
        A.parts[i].y += A.parts[i].vy * dt;
        A.parts[i].vx *= 0.92f;
        A.parts[i].vy *= 0.92f;
    }

    if (A.st != ST_PLAY) return;

    if (A.ph != PH_POINT_OVER) A.ph_t += dt;
    for (int i = 0; i < 2; i++) {
        if (A.p[i].swing_t > 0.0f) A.p[i].swing_t = fmaxf(0.0f, A.p[i].swing_t - dt);
        if (A.p[i].lunge_t > 0.0f) A.p[i].lunge_t = fmaxf(0.0f, A.p[i].lunge_t - dt);
    }

    /* 1. Move local player p[0]: ultra-responsive direct Gyro tilt OR 1:1 Touch drag, with independent auto-depth! */
    float p0_spd = (A.p[0].ch == CHAR_MAYA) ? 5.80f : 5.40f;
    bool gyro_driving = false;
    if (!A.t_down && A.save.gyro_on && m && m->valid) {
        if (A.gyro_need_zero) { A.gx0 = m->gx; A.gy0 = m->gy; A.gyro_need_zero = false; }
        float gx = m->gx - A.gx0;
        const float dead = 0.04f;
        const float full = 0.28f;
        if (fabsf(gx) > dead) {
            float sign = (gx > 0.0f) ? 1.0f : -1.0f;
            float mag = clampf((fabsf(gx) - dead) / (full - dead), 0.0f, 1.0f);
            /* Fast arcade gyro footwork: 2.4 -> 7.6 units/s (full court edge-to-edge in ~0.24s!) */
            float gspd = (2.4f + mag * 5.2f) * (A.p[0].ch == CHAR_MAYA ? 1.08f : 1.0f);
            float prev_x = A.p[0].x;
            A.p[0].x = clampf(A.p[0].x + sign * gspd * dt, -0.92f, 0.92f);
            A.p[0].tx = A.p[0].x;
            A.p[0].vx = (A.p[0].x - prev_x) / dt;
            A.p[0].anim += fabsf(A.p[0].x - prev_x) * 8.5f;
            gyro_driving = true;
            A.gyro_active = true;
        } else if (A.gyro_active) {
            A.p[0].tx = A.p[0].x; /* stops crisply on level wrist without cancelling touch taps! */
            A.gyro_active = false;
        }
    } else {
        A.gyro_active = false;
    }
    if (A.ph == PH_SERVE_WAIT && A.server == 0) {
        A.p[0].ty = 0.90f;
    } else if (A.ph == PH_RALLY && A.ball.active && A.ball.vy > 0.0f) {
        A.p[0].ty = (A.ball.land_valid && A.ball.land_y > 0.05f)
                    ? clampf(A.ball.land_y + 0.20f, 0.68f, 0.96f)
                    : 0.84f;
    } else {
        A.p[0].ty = 0.86f;
    }
    {
        /* Decouple horizontal X and auto-depth Y so depth adjustments NEVER steal lateral speed! */
        if (!gyro_driving) {
            float dx = A.p[0].tx - A.p[0].x;
            if (fabsf(dx) > 0.012f) {
                float step = clampf(dx, -p0_spd * dt, p0_spd * dt);
                A.p[0].x += step;
                A.p[0].vx = step / dt;
                A.p[0].anim += fabsf(step) * 8.5f;
            } else {
                A.p[0].vx = 0;
            }
        }
        float dy = A.p[0].ty - A.p[0].y;
        if (fabsf(dy) > 0.01f) {
            float ystep = clampf(dy, -3.2f * dt, 3.2f * dt);
            A.p[0].y += ystep;
            A.p[0].vy = ystep / dt;
        } else {
            A.p[0].vy = 0;
        }
        /* Auto-switch Forehand (+1) vs Backhand (-1) when moving across left/right sides of screen! */
        if (A.p[0].swing_t <= 0.0f) {
            A.p[0].swing_side = stance_side_for(&A.p[0]);
        }
        /* Smoothly glide visual torso offset so racket head always tracks right onto p[0].x */
        float tgt_vs = (float)(A.p[0].swing_side ? A.p[0].swing_side : 1);
        A.p[0].vis_side += (tgt_vs - A.p[0].vis_side) * fminf(1.0f, dt * 18.0f);
    }

    /* Guest in 2P BLE smoothly interpolates remote p[1] & lets Host govern ball/rules */
    if (A.mode == MODE_BLE_2P && !A.mp_is_host) {
        float dx = A.p[1].tx - A.p[1].x, dy = A.p[1].ty - A.p[1].y;
        float d = sqrtf(dx * dx + dy * dy);
        A.p[1].x += dx * fminf(1.0f, dt * 18.0f);
        A.p[1].y += dy * fminf(1.0f, dt * 18.0f);
        if (d > 0.02f) A.p[1].anim += d * 10.0f;
        return;
    }

    /* 2. Move opponent p[1] (AI, Tabletop P2, or BLE Guest) */
    if (A.mode == MODE_QUICK_1P || A.mode == MODE_CUP_1P) {
        update_ai_opponent(dt);
    } else {
        float p1_spd = 2.40f;
        float dx = A.p[1].tx - A.p[1].x, dy = A.p[1].ty - A.p[1].y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d > 0.015f) {
            float mv = fminf(d, p1_spd * dt);
            A.p[1].vx = (dx / d) * (mv / dt);
            A.p[1].vy = (dy / d) * (mv / dt);
            A.p[1].x += (dx / d) * mv;
            A.p[1].y += (dy / d) * mv;
            A.p[1].anim += mv * 9.0f;
        } else {
            A.p[1].vx = A.p[1].vy = 0;
        }
        if (A.p[1].swung_cmd) {
            A.p[1].swung_cmd = false;
            if (A.ph == PH_SERVE_WAIT && A.server == 1) execute_serve(1, false);
            else try_player_hit(1, true);
        }
        /* Friendly auto-return if Tabletop/BLE Guest is positioned right on the ball */
        try_player_hit(1, false);
    }

    /* 3. Friendly auto-return for P1 when positioned right on the ball (active tap/BOOT gives Power!) */
    if (A.p[1].swing_t <= 0.0f) {
        A.p[1].swing_side = stance_side_for(&A.p[1]);
    }
    try_player_hit(0, false);

    /* 4. Step 3D ball physics */
    step_ball_physics(dt);

    /* 5. Point-over transition */
    if (A.ph == PH_POINT_OVER && A.ph_t <= 0.0f) {
        if (A.winner == 2) {
            /* Launch next Grand Slam Cup stage! */
            uint8_t nxt_court = (uint8_t)((A.court + 1) % COURT_COUNT);
            uint8_t nxt_diff = (uint8_t)clampi(A.cup_round, 0, 2);
            uint8_t nxt_rival = (uint8_t)((A.p[0].ch + 1 + A.cup_round) % CHAR_COUNT);
            ac_start_match(MODE_CUP_1P, nxt_court, nxt_diff, A.p[0].ch, nxt_rival);
        } else if (A.winner >= 0) {
            A.st = ST_GAMEOVER;
        } else {
            setup_point();
        }
    } else if (A.ph == PH_POINT_OVER) {
        A.ph_t -= dt;
    }
}

void game_frame_begin(void) { draw_prepare(); }
int game_brightness(void) { return 235; }
int game_frame_ms(void) { return 16; }

void game_sound_state(game_sound_t *out)
{
    out->title = (A.st == ST_TITLE);
    out->lobby = (A.st == ST_LOBBY);
    out->playing = (A.st == ST_PLAY);
    out->paused = (A.st == ST_PAUSE);
    out->gameover = (A.st == ST_GAMEOVER);
    out->match_point = (A.p[0].games + 1 >= A.win_games && A.p[0].pts >= 3) ||
                       (A.p[1].games + 1 >= A.win_games && A.p[1].pts >= 3);
    out->court = A.court;
    out->rally = A.rally;
    out->sound_mode = A.save.sound_mode;
}

void game_status(char *out, size_t n)
{
    static const char *const STN[] = {"TITLE", "LOBBY", "PLAY", "PAUSE", "GAMEOVER"};
    static const char *const MDN[] = {"QUICK1P", "CUP1P", "TABLE2P", "BLE2P"};
    static const char *const CTN[] = {"GRASS", "CLAY", "NIGHT"};
    snprintf(out, n,
             "st=%s mode=%s court=%s ph=%d g=%u-%u pts=%u-%u rally=%u ball=(%.2f,%.2f,%.2f) p1=(%.2f,%.2f) p2=(%.2f,%.2f) mp=%d",
             STN[A.st], MDN[A.mode], CTN[A.court % COURT_COUNT], (int)A.ph,
             A.p[0].games, A.p[1].games, A.p[0].pts, A.p[1].pts, A.rally,
             A.ball.x, A.ball.y, A.ball.z, A.p[0].x, A.p[0].y, A.p[1].x, A.p[1].y, (int)A.mp_state);
}

// DISCO DROP — Circular Radial Tetris Engine with Turntable Touch, Beat-Synced Scoring & Fever Mode.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F        3.14159265f
#define TWO_PI_F    6.28318530f
#define SAVE_MAGIC  0x44534331u /* "DSC1" */
#define EV_QSIZE    32

disco_t D;

static game_ev_t s_q[EV_QSIZE];
static volatile int s_qh, s_qt;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int   irand(int n) { return n > 0 ? (int)(plat_rand() % (uint32_t)n) : 0; }
static float frand(void) { return (float)(plat_rand() & 0xFFFFu) / 65535.0f; }

int wrap_col(int c)
{
    c %= COLS;
    return c < 0 ? c + COLS : c;
}

/* Classic 7 tetrominoes mapped to polar (dc = angular column CW, dr = radial ring outward) */
void piece_cells(uint8_t type, uint8_t rot, cell_off_t out[4])
{
    static const cell_off_t SHAPES[7][4][4] = {
        /* PC_I (1): 4-arc strip / radial spike */
        {
            {{-1, 0}, {0, 0}, {1, 0}, {2, 0}},
            {{0, -1}, {0, 0}, {0, 1}, {0, 2}},
            {{-1, 0}, {0, 0}, {1, 0}, {2, 0}},
            {{0, -1}, {0, 0}, {0, 1}, {0, 2}},
        },
        /* PC_O (2): 2x2 disco square */
        {
            {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
            {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
            {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
            {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
        },
        /* PC_T (3): T-arc */
        {
            {{-1, 0}, {0, 0}, {1, 0}, {0, 1}},
            {{0, -1}, {0, 0}, {0, 1}, {1, 0}},
            {{-1, 0}, {0, 0}, {1, 0}, {0, -1}},
            {{0, -1}, {0, 0}, {0, 1}, {-1, 0}},
        },
        /* PC_S (4): S zig-arc */
        {
            {{-1, 0}, {0, 0}, {0, 1}, {1, 1}},
            {{0, 1},  {0, 0}, {1, 0}, {1, -1}},
            {{-1, 0}, {0, 0}, {0, 1}, {1, 1}},
            {{0, 1},  {0, 0}, {1, 0}, {1, -1}},
        },
        /* PC_Z (5): Z zig-arc */
        {
            {{-1, 1}, {0, 1}, {0, 0}, {1, 0}},
            {{0, -1}, {0, 0}, {1, 0}, {1, 1}},
            {{-1, 1}, {0, 1}, {0, 0}, {1, 0}},
            {{0, -1}, {0, 0}, {1, 0}, {1, 1}},
        },
        /* PC_J (6): J hook */
        {
            {{-1, 1}, {-1, 0}, {0, 0}, {1, 0}},
            {{0, 1},  {1, 1},  {0, 0}, {0, -1}},
            {{-1, 0}, {0, 0},  {1, 0}, {1, -1}},
            {{0, 1},  {0, 0},  {0, -1}, {-1, -1}},
        },
        /* PC_L (7): L hook */
        {
            {{-1, 0}, {0, 0}, {1, 0}, {1, 1}},
            {{0, 1},  {0, 0}, {0, -1}, {1, -1}},
            {{-1, -1}, {-1, 0}, {0, 0}, {1, 0}},
            {{-1, 1}, {0, 1}, {0, 0}, {0, -1}},
        },
    };
    int idx = (type >= 1 && type <= 7) ? (type - 1) : 0;
    int r = rot & 3;
    for (int i = 0; i < 4; i++) out[i] = SHAPES[idx][r][i];
}

static void save_persist(void)
{
    D.save.magic = SAVE_MAGIC;
    plat_save(&D.save, sizeof(D.save));
}

static void add_popup(const char *txt, float x, float y, uint8_t col)
{
    int slot = 0;
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (D.pops[i].life > 0 && fabsf(D.pops[i].y - y) < 12.0f) {
            y = D.pops[i].y + 12.0f;
        }
    }
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (D.pops[i].life <= 0) { slot = i; break; }
        if (D.pops[i].life < D.pops[slot].life) slot = i;
    }
    snprintf(D.pops[slot].text, sizeof(D.pops[slot].text), "%.17s", txt);
    D.pops[slot].x = x;
    D.pops[slot].y = y;
    D.pops[slot].life = 1.15f;
    D.pops[slot].col = col;
}

static void spawn_burst(float x, float y, uint8_t col, int count, float spd)
{
    for (int k = 0; k < count; k++) {
        int slot = -1;
        for (int i = 0; i < MAX_PARTS; i++) {
            if (D.parts[i].life <= 0) { slot = i; break; }
        }
        if (slot < 0) slot = irand(MAX_PARTS);
        float ang = frand() * TWO_PI_F;
        float v = spd * (0.45f + 0.85f * frand());
        D.parts[slot] = (part_t){
            .x = x, .y = y,
            .vx = cosf(ang) * v, .vy = sinf(ang) * v,
            .life = 0.45f + 0.40f * frand(),
            .max_life = 0.85f,
            .col = col,
            .sz = (uint8_t)(1 + (irand(3) == 0 ? 1 : 0)),
        };
    }
}

static void spawn_ring_burst(int ring)
{
    float rad = (float)(WELL_R0 + ring * RING_THICK + RING_THICK / 2);
    for (int c = 0; c < COLS; c++) {
        float ang = ((float)c + 0.5f) * (TWO_PI_F / COLS) - PI_F * 0.5f;
        float px = LC + cosf(ang) * rad;
        float py = LC + sinf(ang) * rad;
        uint8_t col = (uint8_t)(144 + ((c * 2 + ring * 5) & 31));
        spawn_burst(px, py, col, 2, 58.0f);
    }
}

static bool piece_fits(uint8_t type, uint8_t rot, int col, int ring)
{
    cell_off_t cells[4];
    piece_cells(type, rot, cells);
    for (int i = 0; i < 4; i++) {
        int r = ring + cells[i].dr;
        int c = wrap_col(col + cells[i].dc);
        if (r < 0 || r >= RINGS + 3) return false;
        if (D.grid[r][c] != 0) return false;
    }
    return true;
}

static void update_ghost(void)
{
    if (D.cur_type == 0) { D.ghost_ring = 0; return; }
    int r = D.cur_ring;
    while (r > 0 && piece_fits(D.cur_type, D.cur_rot, D.cur_col, r - 1)) r--;
    D.ghost_ring = (int8_t)r;
}

static void refill_bag(void)
{
    for (int i = 0; i < 7; i++) D.bag[i] = (uint8_t)(i + 1);
    for (int i = 6; i > 0; i--) {
        int j = irand(i + 1);
        uint8_t tmp = D.bag[i];
        D.bag[i] = D.bag[j];
        D.bag[j] = tmp;
    }
    D.bag_idx = 0;
}

static uint8_t pop_bag(void)
{
    if (D.bag_idx >= 7) refill_bag();
    return D.bag[D.bag_idx++];
}

static float calc_bpm(void)
{
    float base = (D.save.track == 0) ? 122.0f : (D.save.track == 1) ? 126.0f : 130.0f;
    float lv_boost = (float)(D.level > 1 ? D.level - 1 : 0) * 0.9f;
    float fev = (D.fever_t > 0) ? 4.0f : 0.0f;
    return clampf(base + lv_boost + fev, 118.0f, 144.0f);
}

static void finish_gameover(void)
{
    D.st = ST_GAMEOVER;
    D.cur_type = 0;
    D.soft_drop = false;
    D.shake_t = 0.35f;
    D.flash_t = 0.30f;
    D.flash_col = 196; /* red strobe */
    plat_sfx(SFX_GAMEOVER);

    bool changed = false;
    if (D.mode == MODE_CLASSIC && D.score > D.save.best_classic) {
        D.save.best_classic = D.score;
        D.new_best = true;
        changed = true;
    } else if (D.mode == MODE_FEVER && D.score > D.save.best_fever) {
        D.save.best_fever = D.score;
        D.new_best = true;
        changed = true;
    }
    if (D.rings_cleared > D.save.best_rings) {
        D.save.best_rings = D.rings_cleared;
        changed = true;
    }
    if (changed) save_persist();
}

static void spawn_piece(void)
{
    D.cur_type = D.next_type ? D.next_type : pop_bag();
    D.next_type = pop_bag();
    D.cur_rot = 0;
    D.cur_col = 0; /* 12 o'clock top center! */
    D.cur_ring = SPAWN_RING;
    D.fall_acc = 0;
    D.lock_t = 0;
    D.lock_resets = 0;
    D.touching_floor = false;

    /* Try spawn at ring 7, then ring 8 if tall piece clips outer stack */
    if (!piece_fits(D.cur_type, D.cur_rot, D.cur_col, D.cur_ring)) {
        if (piece_fits(D.cur_type, D.cur_rot, D.cur_col, SPAWN_RING + 1)) {
            D.cur_ring = SPAWN_RING + 1;
        } else {
            finish_gameover();
            return;
        }
    }
    update_ghost();
}

static void start_game(gmode_t m)
{
    memset(D.grid, 0, sizeof(D.grid));
    memset(D.parts, 0, sizeof(D.parts));
    memset(D.pops, 0, sizeof(D.pops));
    D.mode = m;
    D.st = ST_PLAY;
    D.score = 0;
    D.rings_cleared = 0;
    D.level = (m == MODE_FEVER) ? 3 : 1;
    D.combo = 0;
    D.fever_meter = (m == MODE_FEVER) ? 55.0f : 0.0f;
    D.fever_t = 0;
    D.clear_mask = 0;
    D.clear_count = 0;
    D.clear_t = 0;
    D.new_best = false;
    D.soft_drop = false;
    D.t_down = false;
    D.gyro_accum = 0;
    D.gyro_need_zero = true;
    D.bpm = calc_bpm();
    refill_bag();
    D.next_type = pop_bag();
    spawn_piece();
    plat_sfx(SFX_TAP);
}

static void activate_fever(void)
{
    D.fever_t = 12.0f;
    D.fever_meter = 0;
    D.flash_t = 0.35f;
    D.flash_col = 152;
    D.bpm = calc_bpm();
    plat_sfx(SFX_FEVER);
    add_popup("DISCO FEVER 2X!", LC, 58, 178);
    spawn_burst(LC, LC, 152, 16, 85.0f);
}

static void check_full_rings(void)
{
    uint8_t mask = 0;
    int cnt = 0;
    for (int r = 0; r < RINGS; r++) {
        bool full = true;
        for (int c = 0; c < COLS; c++) {
            if (D.grid[r][c] == 0) { full = false; break; }
        }
        if (full) {
            mask |= (uint8_t)(1u << r);
            cnt++;
            spawn_ring_burst(r);
        }
    }
    if (cnt > 0) {
        D.clear_mask = mask;
        D.clear_count = cnt;
        D.clear_t = 0.30f;
        D.combo++;
        D.shake_t = 0.14f + 0.06f * cnt;
        D.flash_t = 0.20f;
        D.flash_col = (cnt >= 4) ? 178 : 180;

        static const uint32_t BASE[5] = {0, 150, 400, 800, 1600};
        uint32_t pts = BASE[cnt > 4 ? 4 : cnt] * (uint32_t)D.level;
        if (D.combo > 1) pts += (uint32_t)(D.combo - 1) * 75u * (uint32_t)D.level;
        if (D.fever_t > 0) pts *= 2u;
        D.score += pts;

        if (cnt >= 4) {
            plat_sfx(SFX_TETRIS);
            add_popup("DISCO QUAD!!", LC, 70, 178);
            activate_fever();
        } else {
            plat_sfx(cnt == 1 ? SFX_CLEAR1 : (cnt == 2 ? SFX_CLEAR2 : SFX_CLEAR3));
            const char *lbl = (cnt == 1) ? "RING CLEAR!" : (cnt == 2) ? "DOUBLE RING!" : "TRIPLE RING!";
            add_popup(lbl, LC, 72, (cnt >= 2) ? 178 : 180);
            if (D.fever_t <= 0) {
                D.fever_meter = clampf(D.fever_meter + cnt * 24.0f + (D.combo > 1 ? 10.0f : 0.0f), 0.0f, 100.0f);
                if (D.fever_meter >= 100.0f) activate_fever();
            }
        }
        if (D.combo >= 2) {
            char cb[18];
            snprintf(cb, sizeof(cb), "COMBO X%d!", D.combo);
            add_popup(cb, LC, 86, 179);
        }
    } else {
        D.combo = 0;
        spawn_piece();
    }
}

static void finish_clear_collapse(void)
{
    int dst = 0;
    for (int src = 0; src < RINGS + 3; src++) {
        if (src < RINGS && (D.clear_mask & (1u << src))) continue;
        if (dst != src) memcpy(D.grid[dst], D.grid[src], COLS);
        dst++;
    }
    while (dst < RINGS + 3) {
        memset(D.grid[dst], 0, COLS);
        dst++;
    }

    D.rings_cleared = (uint16_t)(D.rings_cleared + D.clear_count);
    uint8_t new_lv = (uint8_t)((D.mode == MODE_FEVER ? 3 : 1) + (D.rings_cleared / 4));
    if (new_lv > 15) new_lv = 15;
    if (new_lv > D.level) {
        D.level = new_lv;
        D.bpm = calc_bpm();
        plat_sfx(SFX_LEVEL);
        char lb[18];
        snprintf(lb, sizeof(lb), "LEVEL %d!", D.level);
        add_popup(lb, LC, 60, 180);
    }

    D.clear_mask = 0;
    D.clear_count = 0;
    D.clear_t = 0;
    spawn_piece();
}

static void lock_piece(bool hard_dropped)
{
    if (D.cur_type == 0) return;
    cell_off_t cells[4];
    piece_cells(D.cur_type, D.cur_rot, cells);
    bool overflow = false;
    for (int i = 0; i < 4; i++) {
        int r = D.cur_ring + cells[i].dr;
        int c = wrap_col(D.cur_col + cells[i].dc);
        if (r >= RINGS) overflow = true;
        if (r >= 0 && r < RINGS + 3) D.grid[r][c] = D.cur_type;
    }

    /* Small sparkle at piece center */
    float rad = (float)(WELL_R0 + D.cur_ring * RING_THICK + RING_THICK / 2);
    float ang = ((float)D.cur_col + 0.5f) * (TWO_PI_F / COLS) - PI_F * 0.5f;
    uint8_t pcol = (uint8_t)(32 + (D.cur_type - 1) * 8 + 4);
    spawn_burst(LC + cosf(ang) * rad, LC + sinf(ang) * rad, pcol, hard_dropped ? 10 : 4, hard_dropped ? 55.0f : 30.0f);

    D.cur_type = 0;
    D.soft_drop = false;

    if (overflow) {
        finish_gameover();
        return;
    }
    if (!hard_dropped) plat_sfx(SFX_LOCK);
    check_full_rings();
}

static bool move_col(int dc)
{
    if (D.st != ST_PLAY || D.cur_type == 0 || D.clear_t > 0) return false;
    int nc = wrap_col(D.cur_col + dc);
    if (piece_fits(D.cur_type, D.cur_rot, nc, D.cur_ring)) {
        D.cur_col = (int8_t)nc;
        if (D.touching_floor && D.lock_resets < 8) {
            D.lock_t = 0;
            D.lock_resets++;
        }
        update_ghost();
        plat_sfx(SFX_MOVE);
        return true;
    }
    return false;
}

static bool rotate_piece(void)
{
    if (D.st != ST_PLAY || D.cur_type == 0 || D.clear_t > 0) return false;
    uint8_t nrot = (D.cur_rot + 1) & 3;
    static const int8_t KICKS[8][2] = {
        {0, 0}, {1, 0}, {-1, 0}, {0, 1}, {2, 0}, {-2, 0}, {1, 1}, {-1, 1}
    };
    for (int k = 0; k < 8; k++) {
        int nc = wrap_col(D.cur_col + KICKS[k][0]);
        int nr = D.cur_ring + KICKS[k][1];
        if (piece_fits(D.cur_type, nrot, nc, nr)) {
            D.cur_rot = nrot;
            D.cur_col = (int8_t)nc;
            D.cur_ring = (int8_t)nr;
            if (D.touching_floor && D.lock_resets < 8) {
                D.lock_t = 0;
                D.lock_resets++;
            }
            update_ghost();
            plat_sfx(SFX_ROTATE);
            return true;
        }
    }
    return false;
}

static void hard_drop(void)
{
    if (D.st != ST_PLAY || D.cur_type == 0 || D.clear_t > 0) return;
    int dropped = 0;
    while (D.cur_ring > 0 && piece_fits(D.cur_type, D.cur_rot, D.cur_col, D.cur_ring - 1)) {
        D.cur_ring--;
        dropped++;
    }
    D.score += (uint32_t)(dropped * 4 * (D.fever_t > 0 ? 2 : 1));
    D.shake_t = 0.08f;

    /* On-the-beat disco drop bonus! */
    float bp = D.beat_accum - floorf(D.beat_accum);
    bool on_beat = (bp < 0.22f || bp > 0.78f);
    if (on_beat && dropped >= 1) {
        uint32_t bonus = (D.fever_t > 0) ? 100u : 50u;
        D.score += bonus;
        if (D.fever_t <= 0) {
            D.fever_meter = clampf(D.fever_meter + 14.0f, 0.0f, 100.0f);
            if (D.fever_meter >= 100.0f) activate_fever();
        }
        plat_sfx(SFX_BEAT_DROP);
        add_popup("ON BEAT +50", LC, 64, 178);
    } else {
        plat_sfx(SFX_DROP);
    }
    lock_piece(true);
}

/* ------------------------------------------------------------------ Input & Events */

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

static float angle_delta(float a, float b)
{
    float d = a - b;
    while (d > PI_F) d -= TWO_PI_F;
    while (d < -PI_F) d += TWO_PI_F;
    return d;
}

static void handle_title_tap(float x, float y)
{
    if (y >= 134 && y <= 166 && x >= 56 && x <= 176) {
        start_game(D.mode);
    } else if (y >= 170 && y <= 198 && x >= 38 && x <= 114) {
        D.mode = (D.mode == MODE_CLASSIC) ? MODE_FEVER : MODE_CLASSIC;
        plat_sfx(SFX_TAP);
    } else if (y >= 170 && y <= 198 && x >= 118 && x <= 194) {
        D.save.track = (uint8_t)((D.save.track + 1) % 3);
        D.bpm = calc_bpm();
        save_persist();
        plat_sfx(SFX_TAP);
    } else if (y < 134) {
        /* Tap disco ball on title -> quick start! */
        start_game(D.mode);
    }
}

static void handle_pause_tap(float x, float y)
{
    if (x < 48 || x > 184) { D.st = ST_PLAY; D.gyro_need_zero = true; plat_sfx(SFX_TAP); return; }
    if (y >= 62 && y < 84) {
        D.st = ST_PLAY;
        D.gyro_need_zero = true;
        plat_sfx(SFX_TAP);
    } else if (y >= 84 && y < 106) {
        D.save.track = (uint8_t)((D.save.track + 1) % 3);
        D.bpm = calc_bpm();
        save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 106 && y < 128) {
        D.save.vol_mode = (uint8_t)((D.save.vol_mode + 1) % 3);
        plat_set_volume_mode(D.save.vol_mode);
        save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 128 && y < 150) {
        D.save.gyro_on ^= 1;
        D.gyro_need_zero = true;
        D.gyro_accum = 0;
        save_persist();
        plat_sfx(SFX_TAP);
    } else if (y >= 150 && y < 172) {
        start_game(D.mode);
    } else if (y >= 172 && y < 198) {
        save_persist();
        plat_open_library();
    }
}

static void handle_gameover_tap(float x, float y)
{
    if (y >= 134 && y <= 166) {
        start_game(D.mode);
    } else if (y >= 170 && y <= 200) {
        D.st = ST_TITLE;
        plat_sfx(SFX_TAP);
    }
}

static void handle_event(const game_ev_t *e)
{
    switch (e->type) {
    case EV_PWR_HOLD:
        save_persist();
        plat_power_off();
        return;

    case EV_PWR_TAP:
        if (D.st == ST_PLAY) { D.st = ST_PAUSE; plat_sfx(SFX_TAP); }
        else if (D.st == ST_PAUSE) { D.st = ST_PLAY; D.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        else if (D.st == ST_GAMEOVER) { D.st = ST_TITLE; plat_sfx(SFX_TAP); }
        else if (D.st == ST_TITLE) {
            D.save.vol_mode = (uint8_t)((D.save.vol_mode + 1) % 3);
            plat_set_volume_mode(D.save.vol_mode);
            save_persist();
            plat_sfx(SFX_TAP);
        }
        return;

    case EV_BOOT_DOWN:
        D.boot_down = true;
        D.boot_down_t = D.t;
        if (D.st == ST_TITLE) start_game(D.mode);
        else if (D.st == ST_GAMEOVER) start_game(D.mode);
        else if (D.st == ST_PAUSE) { D.st = ST_PLAY; D.gyro_need_zero = true; plat_sfx(SFX_TAP); }
        return;

    case EV_BOOT_UP:
        if (D.st == ST_PLAY && D.boot_down && !D.soft_drop && (D.t - D.boot_down_t) < 0.24f) {
            rotate_piece();
        }
        D.boot_down = false;
        D.soft_drop = false;
        return;

    case EV_TOUCH_DOWN: {
        D.t_down = true;
        D.t_start_x = e->x;
        D.t_start_y = e->y;
        float dx = e->x - LC, dy = e->y - LC;
        D.t_start_r = sqrtf(dx * dx + dy * dy);
        D.t_start_ang = atan2f(dy, dx);
        D.t_prev_ang = D.t_start_ang;
        D.t_ang_accum = 0;
        D.t_start_time = D.t;
        D.t_dragged = false;
        return;
    }

    case EV_TOUCH_MOVE: {
        if (!D.t_down || D.st != ST_PLAY) return;
        float dx = e->x - LC, dy = e->y - LC;
        float r = sqrtf(dx * dx + dy * dy);
        float ang = atan2f(dy, dx);

        /* Turntable angular spin around center Disco Ball! */
        if (r >= 20.0f && D.t_start_r >= 20.0f) {
            float da = angle_delta(ang, D.t_prev_ang);
            D.t_prev_ang = ang;
            D.t_ang_accum += da;
            const float step_rad = TWO_PI_F / (float)COLS; /* 22.5 deg per column */
            while (D.t_ang_accum >= step_rad * 0.85f) {
                D.t_ang_accum -= step_rad;
                D.t_dragged = true;
                move_col(1);
            }
            while (D.t_ang_accum <= -step_rad * 0.85f) {
                D.t_ang_accum += step_rad;
                D.t_dragged = true;
                move_col(-1);
            }
        }
        return;
    }

    case EV_TOUCH_UP: {
        if (!D.t_down) return;
        D.t_down = false;
        float dx = e->x - LC, dy = e->y - LC;
        float r = sqrtf(dx * dx + dy * dy);

        if (D.st == ST_TITLE) { handle_title_tap(e->x, e->y); return; }
        if (D.st == ST_PAUSE) { handle_pause_tap(e->x, e->y); return; }
        if (D.st == ST_GAMEOVER) { handle_gameover_tap(e->x, e->y); return; }

        /* ST_PLAY gestures */
        if (!D.t_dragged) {
            float inward = D.t_start_r - r;
            if (D.t_start_r < 28.0f || inward > 20.0f) {
                /* Tap center Disco Ball OR swipe inward -> HARD DROP (SLAM!) */
                hard_drop();
            } else {
                /* Quick tap anywhere on the ring well -> ROTATE 90 CW! */
                rotate_piece();
            }
        }
        return;
    }

    case EV_SET:
        switch (e->a) {
        case SET_MODE:  D.mode = e->b ? MODE_FEVER : MODE_CLASSIC; break;
        case SET_TRACK: D.save.track = (uint8_t)(e->b % 3); D.bpm = calc_bpm(); break;
        case SET_SOUND: D.save.vol_mode = (uint8_t)(e->b % 3); plat_set_volume_mode(D.save.vol_mode); break;
        case SET_GYRO:  D.save.gyro_on = e->b ? 1 : 0; break;
        case SET_LEVEL: D.level = (uint8_t)clampf((float)e->b, 1, 15); D.bpm = calc_bpm(); break;
        case SET_FEVER: if (e->b) activate_fever(); else D.fever_t = 0; break;
        case SET_FILL_RING: {
            /* Test helper: fill ring e->b with 15 cells leaving col 0 open, and aim a vertical I-spike! */
            int r = (int)clampf((float)e->b, 0, RINGS - 1);
            for (int c = 1; c < COLS; c++) D.grid[r][c] = (uint8_t)(1 + (c % 7));
            D.grid[r][0] = 0;
            for (int rr = r + 1; rr < RINGS + 3; rr++) D.grid[rr][0] = 0;
            D.cur_type = PC_I;
            D.cur_rot = 1;
            D.cur_col = 0;
            D.cur_ring = SPAWN_RING;
            update_ghost();
            break;
        }
        }
        return;
    }
}

/* ------------------------------------------------------------------ Lifecycle & Tick */

void game_init(void)
{
    memset(&D, 0, sizeof(D));
    draw_init_luts();

    disco_save_t loaded = {0};
    if (plat_load(&loaded, sizeof(loaded)) == sizeof(loaded) && loaded.magic == SAVE_MAGIC) {
        D.save = loaded;
        if (D.save.vol_mode > 2) D.save.vol_mode = 2;
        if (D.save.track > 2) D.save.track = 0;
        if (!(D.save.flags & 0x01)) {
            D.save.gyro_on = 1; /* migrate existing saves to Gyro-on default while keeping scores */
            D.save.flags |= 0x01;
            save_persist();
        }
    } else {
        D.save.magic = SAVE_MAGIC;
        D.save.vol_mode = 2; /* LOUD disco music by default! */
        D.save.track = 0;
        D.save.gyro_on = 1;  /* Gyro tilt spin ON by default! */
        D.save.flags = 0x01;
    }
    D.gyro_need_zero = true;
    plat_set_volume_mode(D.save.vol_mode);
    D.st = ST_TITLE;
    D.mode = MODE_CLASSIC;
    D.level = 1;
    D.bpm = calc_bpm();
    D.pal_gen = 1;

    /* Populate a cheerful animated demo ring pattern behind the Title Screen */
    for (int c = 0; c < COLS; c++) {
        D.grid[0][c] = (uint8_t)(1 + (c % 7));
        if ((c % 3) != 0) D.grid[1][c] = (uint8_t)(1 + ((c + 2) % 7));
        if ((c % 4) == 1) D.grid[2][c] = (uint8_t)(1 + ((c + 4) % 7));
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    D.t = t;
    D.dt = dt = clampf(dt, 0.001f, 0.05f);

    game_ev_t ev;
    while (ev_pop(&ev)) handle_event(&ev);

    /* Continuous disco beat clock & mirror-ball spin */
    D.bpm = calc_bpm();
    float prev_beat = floorf(D.beat_accum);
    if (D.st != ST_PAUSE) {
        D.beat_accum += dt * (D.bpm / 60.0f);
        if (floorf(D.beat_accum) > prev_beat) {
            D.beat_pulse = 1.0f;
        }
    }
    D.beat_pulse = fmaxf(0.0f, D.beat_pulse - dt * 4.2f);
    D.ball_angle = fmodf(D.ball_angle + dt * (D.fever_t > 0 ? 58.0f : 32.0f), 256.0f);
    D.beam_angle = fmodf(D.beam_angle + dt * (D.fever_t > 0 ? 44.0f : 22.0f), 256.0f);
    if (D.shake_t > 0) D.shake_t = fmaxf(0.0f, D.shake_t - dt);
    if (D.flash_t > 0) D.flash_t = fmaxf(0.0f, D.flash_t - dt);

    /* Update particles & score popups */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (D.parts[i].life > 0) {
            D.parts[i].x += D.parts[i].vx * dt;
            D.parts[i].y += D.parts[i].vy * dt;
            D.parts[i].vx *= (1.0f - dt * 1.8f);
            D.parts[i].vy *= (1.0f - dt * 1.8f);
            D.parts[i].life -= dt;
        }
    }
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (D.pops[i].life > 0) {
            D.pops[i].y -= 16.0f * dt;
            D.pops[i].life -= dt;
        }
    }

    if (D.st != ST_PLAY) return;

    /* Hold BOOT > 0.22s engages smooth soft-drop */
    if (D.boot_down && (D.t - D.boot_down_t) >= 0.22f) {
        D.soft_drop = true;
    }

    /* Auto-zeroed progressive QMI8658 gyro tilt spin (default control, works alongside touch!) */
    if (D.save.gyro_on && m && m->valid && D.clear_t <= 0 && !D.t_down) {
        if (D.gyro_need_zero) {
            D.gx0 = m->gx;
            D.gyro_need_zero = false;
            D.gyro_accum = 0;
        }
        float rx = m->gx - D.gx0;
        const float dead = 0.11f;
        const float full = 0.36f;
        if (fabsf(rx) > dead) {
            float sign = (rx > 0) ? 1.0f : -1.0f;
            float mag = (fabsf(rx) - dead) / (full - dead);
            if (mag > 1.0f) mag = 1.0f;
            /* Progressive curve: surgical slow nudge on slight tilt, crisp zip on deeper tilt */
            float rate = 1.8f + mag * mag * 7.2f;
            D.gyro_accum += sign * rate * dt;
            if (D.gyro_accum >= 1.0f) { D.gyro_accum -= 1.0f; move_col(1); }
            else if (D.gyro_accum <= -1.0f) { D.gyro_accum += 1.0f; move_col(-1); }
        } else {
            D.gyro_accum *= 0.80f;
        }
    }

    /* Disco Fever countdown */
    if (D.fever_t > 0) {
        D.fever_t = fmaxf(0.0f, D.fever_t - dt);
        if (D.fever_t == 0) D.bpm = calc_bpm();
    }

    /* Ring danger pulse when outer rings 6 or 7 hold blocks */
    bool danger = false;
    for (int r = RINGS - 2; r < RINGS && !danger; r++)
        for (int c = 0; c < COLS; c++)
            if (D.grid[r][c] != 0) { danger = true; break; }
    D.danger_pulse = danger ? (0.5f + 0.5f * sinf(D.t * 10.0f)) : 0.0f;

    /* Handle ring clear strobe animation */
    if (D.clear_t > 0) {
        D.clear_t -= dt;
        if (D.clear_t <= 0) finish_clear_collapse();
        return;
    }

    /* Active piece radial inward gravity + forgiving lock delay */
    if (D.cur_type == 0) return;

    float step_s = fmaxf(0.14f, 0.86f - (float)(D.level - 1) * 0.062f);
    if (D.soft_drop) step_s = 0.075f;

    bool can_fall = (D.cur_ring > 0 && piece_fits(D.cur_type, D.cur_rot, D.cur_col, D.cur_ring - 1));
    if (can_fall) {
        D.touching_floor = false;
        D.lock_t = 0;
        D.fall_acc += dt;
        while (D.fall_acc >= step_s) {
            D.fall_acc -= step_s;
            if (D.cur_ring > 0 && piece_fits(D.cur_type, D.cur_rot, D.cur_col, D.cur_ring - 1)) {
                D.cur_ring--;
                if (D.soft_drop) D.score += 1;
            } else {
                D.touching_floor = true;
                break;
            }
        }
    } else {
        D.touching_floor = true;
        D.lock_t += dt * (D.soft_drop ? 2.5f : 1.0f);
        if (D.lock_t >= 0.50f) {
            lock_piece(false);
        }
    }
    update_ghost();
}

void game_frame_begin(void) { draw_prepare(); }
uint32_t game_palette_gen(void) { return D.pal_gen; }
int game_brightness(void) { return 235; }
int game_frame_ms(void) { return 16; }

void game_sound_state(game_sound_t *out)
{
    if (!out) return;
    out->title = (D.st == ST_TITLE);
    out->playing = (D.st == ST_PLAY);
    out->paused = (D.st == ST_PAUSE);
    out->gameover = (D.st == ST_GAMEOVER);
    out->fever = (D.fever_t > 0);
    out->track = D.save.track;
    out->level = D.level;
    out->bpm = D.bpm;
    out->beat_phase = D.beat_accum - floorf(D.beat_accum);
}

void game_status(char *out, size_t n)
{
    static const char *const STN[4] = {"title", "play", "pause", "gameover"};
    static const char *const TRK[3] = {"mirror", "boogie", "fever"};
    snprintf(out, n,
             "%s mode=%s score=%lu best=%lu rings=%u lv=%u combo=%u fever=%.0f%% | "
             "pc=%u col=%d ring=%d ghost=%d | track=%s bpm=%.0f vol=%u gyro=%u",
             STN[D.st & 3], D.mode == MODE_FEVER ? "fever" : "classic",
             (unsigned long)D.score,
             (unsigned long)(D.mode == MODE_FEVER ? D.save.best_fever : D.save.best_classic),
             (unsigned)D.rings_cleared, (unsigned)D.level, (unsigned)D.combo,
             D.fever_t > 0 ? 100.0f : D.fever_meter,
             (unsigned)D.cur_type, (int)D.cur_col, (int)D.cur_ring, (int)D.ghost_ring,
             TRK[D.save.track % 3], D.bpm, (unsigned)D.save.vol_mode, (unsigned)D.save.gyro_on);
}

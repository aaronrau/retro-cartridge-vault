// Vehicles, people and police: physics, collisions, AI, spawning (see DESIGN.md).
//
// Car model: a kinematic "bicycle" car. Sideways speed decays as e^(-grip*dt) but by no more than
// 250 px/s^2, so hard turns skid; the handbrake drops grip to about 2/s (a drift). The steering
// lock eases off with speed: 38 deg / (1 + v/40); yaw rate = v * tan(lock) / wheelbase.
// Collisions: each car is two circles (front, back) against solid tiles and other cars.
//
// Traffic follows the lane arrows stored per road tile, watches only what is ahead in its lane,
// and turns at junctions 50/25/25. Police chase down a BFS distance field from the player's
// tile, and steer straight at where the player will be once they can see them.
#include <string.h>
#include "game_int.h"

const model_t MODELS[M_COUNT] = {
    /* name       len wid  accel vmax  grip mass  hp */
    {"COMPACT",   12, 7,   80,   115,  15,  1.0f, 70},
    {"SEDAN",     14, 7,   85,   125,  14,  1.2f, 90},
    {"TAXI",      14, 7,   85,   125,  14,  1.2f, 90},
    {"SPORTS",    13, 7,   125,  165,  16,  1.0f, 70},
    {"VAN",       16, 8,   62,   105,  12,  1.8f, 130},
    {"TRUCK",     20, 9,   46,   90,   11,  3.0f, 180},
    {"POLICE",    14, 7,   105,  150,  15,  1.4f, 140},
    {"RIOT VAN",  17, 9,   88,   140,  13,  2.6f, 260},
};

#define TRAFFIC_N 12
#define PEDS_N 14
#define CRUISE 44.0f

static float s_spawn_t, s_ped_t;

float car_speed(const car_t *c) { return sqrtf(c->vx * c->vx + c->vy * c->vy); }

static int dir_of_angle(float a)
{
    int k = (int)floorf((a + PI_F / 4) / (PI_F / 2));
    return (k + 1) & 3;
}
static float angle_of_dir(int d) { return (d - 1) * (PI_F / 2); }

void fx_add(int kind, float x, float y, float life, int value)
{
    int slot = 0;
    float oldest = -1;
    for (int i = 0; i < MAX_FX; i++) {
        if (!W.fx[i].used) { slot = i; oldest = 1e9f; break; }
        if (W.fx[i].t > oldest) { oldest = W.fx[i].t; slot = i; }
    }
    W.fx[slot] = (fx_t){1, (uint8_t)kind, x, y, 0, life, (int16_t)value};
}

/* ------------------------------------------------------------------ spawning */

void car_free(int i)
{
    if (i < 0 || i >= MAX_CARS) return;
    W.cars[i].used = 0;
    if (W.job.car == i) W.job.car = -1;
}

int car_spawn(int model, int colour, int role, float x, float y, float a, float v)
{
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *c = &W.cars[i];
        if (c->used) continue;
        memset(c, 0, sizeof(*c));
        c->used = 1;
        c->model = (uint8_t)model;
        c->colour = (uint8_t)colour;
        c->role = (uint8_t)role;
        c->ai = AI_LANE;
        c->driver = role != R_PARKED;
        c->plan = -1;
        c->x = x, c->y = y, c->a = a;
        c->vx = cosf(a) * v, c->vy = sinf(a) * v;
        c->hp = MODELS[model].hp;
        c->dir = (uint8_t)dir_of_angle(a);
        c->tx = (int16_t)((int)x >> TSH), c->ty = (int16_t)((int)y >> TSH);
        return i;
    }
    return -1;
}

static bool visible(float x, float y, float margin)
{
    float r = VIEW_R / W.z + margin;
    return dist2(x, y, W.cx, W.cy) < r * r;
}

static bool space_free(float x, float y, float r)
{
    for (int i = 0; i < MAX_CARS; i++)
        if (W.cars[i].used && dist2(x, y, W.cars[i].x, W.cars[i].y) < r * r) return false;
    return true;
}

int car_spawn_lane(int model, int colour, int role, int dmin, int dmax)
{
    int ptx = (int)player_x() >> TSH, pty = (int)player_y() >> TSH;
    for (int k = 0; k < 6; k++) {
        int x, y;
        if (!city_random_lane(ptx, pty, dmin, dmax, plat_rand, &x, &y)) continue;
        float wx = x * TS + TS / 2, wy = y * TS + TS / 2;
        if (visible(wx, wy, 24) || !space_free(wx, wy, 24)) continue;
        int d = city_info(x, y) & RI_DIR;
        int i = car_spawn(model, colour, role, wx, wy, angle_of_dir(d), 30);
        if (i < 0) return -1;
        car_t *c = &W.cars[i];
        c->dir = (uint8_t)d;
        c->tx = (int16_t)(x + DIR_DX[d]), c->ty = (int16_t)(y + DIR_DY[d]);
        return i;
    }
    return -1;
}

int ped_spawn(float x, float y, int state)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        ped_t *p = &W.peds[i];
        if (p->used) continue;
        memset(p, 0, sizeof(*p));
        p->used = 1;
        p->state = (uint8_t)state;
        p->shirt = (uint8_t)rndi(CC_COUNT);
        p->skin = (uint8_t)rndi(3);
        p->x = x, p->y = y;
        p->a = rndi(4) * (PI_F / 2);
        return i;
    }
    return -1;
}

static void traffic_spawn(void)
{
    int n = 0, patrol = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *c = &W.cars[i];
        if (!c->used) continue;
        float d2 = dist2(c->x, c->y, player_x(), player_y());
        bool keep = c->role == R_PLAYER || c->role == R_TARGET || (W.in_car && W.car == i) || i == W.job.car;
        if (!keep && d2 > 24.0f * TS * 24.0f * TS && !visible(c->x, c->y, 16)) { car_free(i); continue; }
        if (c->role == R_TRAFFIC) n++;
        if (c->role == R_POLICE && c->ai == AI_LANE) { n++; patrol++; }
    }
    if (n >= TRAFFIC_N) return;
    static const uint8_t pool[] = {M_COMPACT, M_COMPACT, M_SEDAN, M_SEDAN, M_SEDAN, M_TAXI, M_SPORTS, M_VAN, M_VAN, M_TRUCK};
    if (W.heat == 0 && patrol < 2 && rndi(10) == 0) {
        car_spawn_lane(M_POLICE, CC_WHITE, R_POLICE, 9, 15);
        return;
    }
    int m = pool[rndi(sizeof(pool))];
    int col = m == M_TAXI ? CC_YELLOW : rndi(CC_COUNT);
    car_spawn_lane(m, col, R_TRAFFIC, 9, 15);
}

/* ------------------------------------------------------------------ lanes */

static bool is_junction(int x, int y) { return city_is_road(city_tile(x, y)) && (city_info(x, y) & RI_X); }
static bool lane_is(int x, int y, int d)
{
    int f = city_info(x, y);
    return city_is_road(city_tile(x, y)) && (f & RI_LANE) && (f & RI_DIR) == d;
}

/* From junction tile (x, y), can a car leave in direction d (through junction tiles only)? */
static bool turn_ok(int x, int y, int d)
{
    for (int k = 1; k <= 3; k++) {
        int nx = x + DIR_DX[d] * k, ny = y + DIR_DY[d] * k;
        if (is_junction(nx, ny)) continue;
        return lane_is(nx, ny, d);
    }
    return false;
}

static int choose_plan(const car_t *c, bool flee)
{
    int s = c->dir, r = (c->dir + 1) & 3, l = (c->dir + 3) & 3;
    if (flee) {
        /* the way that leads away from the player */
        float px = player_x() - c->x, py = player_y() - c->y, best = 1e9f;
        int pick = s;
        int opts[3] = {s, r, l};
        for (int k = 0; k < 3; k++) {
            float dot = DIR_DX[opts[k]] * px + DIR_DY[opts[k]] * py + rndf() * 20;
            if (dot < best) { best = dot; pick = opts[k]; }
        }
        return pick;
    }
    int k = rndi(4);
    return k < 2 ? s : k == 2 ? r : l;
}

static void next_target(car_t *c, bool flee)
{
    int x = c->tx, y = c->ty;
    if (is_junction(x, y)) {
        if (c->plan >= 0 && c->plan != c->dir && turn_ok(x, y, c->plan)) {
            c->dir = (uint8_t)c->plan;
            c->plan = -1;
        }
        int nx = x + DIR_DX[c->dir], ny = y + DIR_DY[c->dir];
        if (!city_is_road(city_tile(nx, ny))) {
            int r = (c->dir + 1) & 3, l = (c->dir + 3) & 3;
            if (turn_ok(x, y, r)) c->dir = (uint8_t)r;
            else if (turn_ok(x, y, l)) c->dir = (uint8_t)l;
            else if (is_junction(x + DIR_DX[l], y + DIR_DY[l])) c->dir = (uint8_t)l;
            else if (is_junction(x + DIR_DX[r], y + DIR_DY[r])) c->dir = (uint8_t)r;
            else c->dir = (uint8_t)((c->dir + 2) & 3);
            nx = x + DIR_DX[c->dir], ny = y + DIR_DY[c->dir];
        }
        c->tx = (int16_t)nx, c->ty = (int16_t)ny;
        return;
    }
    int nx = x + DIR_DX[c->dir], ny = y + DIR_DY[c->dir];
    if (city_is_road(city_tile(nx, ny))) {
        if (is_junction(nx, ny)) c->plan = (int8_t)choose_plan(c, flee);
        c->tx = (int16_t)nx, c->ty = (int16_t)ny;
        return;
    }
    /* dead end: U-turn into the other lane, which is on the left */
    int l = (c->dir + 3) & 3, ox = x + DIR_DX[l], oy = y + DIR_DY[l];
    c->dir = (uint8_t)((c->dir + 2) & 3);
    if (city_is_road(city_tile(ox, oy))) c->tx = (int16_t)ox, c->ty = (int16_t)oy;
}

/* Put a car that has been off its lane (chasing, pushed) back on the nearest lane going its way. */
static void lane_resync(car_t *c)
{
    int cx = (int)c->x >> TSH, cy = (int)c->y >> TSH, best = 1 << 30;
    for (int dy = -3; dy <= 3; dy++)
        for (int dx = -3; dx <= 3; dx++) {
            int x = cx + dx, y = cy + dy, f = city_info(x, y);
            if (!city_is_road(city_tile(x, y)) || !(f & RI_LANE)) continue;
            int d = f & RI_DIR;
            float err = fabsf(angdiff(angle_of_dir(d), c->a));
            int score = dx * dx + dy * dy + (int)(err * 6);
            if (score < best) {
                best = score;
                c->dir = (uint8_t)d;
                c->tx = (int16_t)(x + DIR_DX[d]), c->ty = (int16_t)(y + DIR_DY[d]);
            }
        }
    c->plan = -1;
}

/* Distance to the nearest thing ahead in this car's lane (cars, the player on foot). */
static float blocked_ahead(int i, float ca, float sa)
{
    const car_t *c = &W.cars[i];
    float best = 999;
    for (int j = 0; j < MAX_CARS; j++) {
        const car_t *o = &W.cars[j];
        if (j == i || !o->used) continue;
        float dx = o->x - c->x, dy = o->y - c->y, along = dx * ca + dy * sa;
        if (along < 4 || along > 44) continue;
        if (fabsf(-dx * sa + dy * ca) < 7 && along < best) best = along;
    }
    if (!W.in_car && W.mode == MODE_PLAY) {
        float dx = W.px - c->x, dy = W.py - c->y, along = dx * ca + dy * sa;
        if (along > 4 && along < 40 && fabsf(-dx * sa + dy * ca) < 6 && along < best) best = along;
    }
    return best;
}

static void ai_lane(int i, float dt, float cruise, bool flee)
{
    car_t *c = &W.cars[i];
    float gx = c->tx * TS + TS / 2, gy = c->ty * TS + TS / 2;
    if (dist2(gx, gy, c->x, c->y) < 64) {
        next_target(c, flee);
        gx = c->tx * TS + TS / 2, gy = c->ty * TS + TS / 2;
    } else if (dist2(gx, gy, c->x, c->y) > 40 * 40) {
        lane_resync(c);   /* knocked off course */
        gx = c->tx * TS + TS / 2, gy = c->ty * TS + TS / 2;
    }
    float ca = cosf(c->a), sa = sinf(c->a), vf = c->vx * ca + c->vy * sa;
    float err = angdiff(atan2f(gy - c->y, gx - c->x), c->a);
    if (c->stun > 0) {   /* just bumped: the driver stops (a chance to take the car) */
        c->stun -= dt;
        c->thr = vf > 3 ? -1 : 0, c->steer = 0, c->hand = true;
        return;
    }
    if (c->back > 0) {
        c->back -= dt;
        c->thr = -0.8f, c->steer = -clampf(err * 2, -1, 1), c->hand = false;
        return;
    }
    c->steer = clampf(err * 2.5f, -1, 1);
    float target = cruise * (fabsf(err) > 0.5f ? 0.5f : 1.0f);
    if (c->plan >= 0 && c->plan != c->dir) target = fminf(target, cruise * 0.6f);
    if (c->think <= 0) {
        float gap = blocked_ahead(i, ca, sa);
        if (gap < 36) target = fminf(target, (gap - 15) * 2.5f);
    } else {
        c->think -= dt;
    }
    c->thr = clampf((target - vf) / 12, -1, 1);
    if (target <= 0 && vf < 3) c->thr = 0;
    c->hand = false;
    /* stuck behind something for a while: back off, then push through */
    if (car_speed(c) < 4) {
        c->stuck += dt;
        if (c->stuck > 3) {
            c->stuck = 0, c->back = 0.6f, c->think = 1.5f;
            if (c->role == R_TRAFFIC && visible(c->x, c->y, 0) && rndi(3) == 0) plat_sfx(SFX_HORN);
        }
    } else {
        c->stuck = 0;
    }
}

/* ------------------------------------------------------------------ police */

static int flow_at(int tx, int ty)
{
    int x = tx - W.flow_x0, y = ty - W.flow_y0;
    if ((unsigned)x >= FLOW_N || (unsigned)y >= FLOW_N) return 255;
    return W.flow[y * FLOW_N + x];
}

void flow_update(void)
{
    int ptx = (int)player_x() >> TSH, pty = (int)player_y() >> TSH;
    if (ptx == W.flow_px && pty == W.flow_py) return;
    W.flow_px = (int16_t)ptx, W.flow_py = (int16_t)pty;
    W.flow_x0 = (int16_t)(ptx - FLOW_N / 2), W.flow_y0 = (int16_t)(pty - FLOW_N / 2);
    memset(W.flow, 255, sizeof(W.flow));
    static uint16_t q[FLOW_N * FLOW_N];
    int head = 0, tail = 0, s = (FLOW_N / 2) * FLOW_N + FLOW_N / 2;
    W.flow[s] = 0;
    q[tail++] = (uint16_t)s;
    while (head < tail) {
        int p = q[head++], x = p % FLOW_N, y = p / FLOW_N, d = W.flow[p];
        if (d >= 254) continue;
        for (int k = 0; k < 4; k++) {
            int nx = x + DIR_DX[k], ny = y + DIR_DY[k];
            if ((unsigned)nx >= FLOW_N || (unsigned)ny >= FLOW_N) continue;
            int np = ny * FLOW_N + nx;
            if (W.flow[np] != 255 || !city_drivable(nx + W.flow_x0, ny + W.flow_y0)) continue;
            /* roads are cheaper: off-road tiles count double and trees four times, so cops keep to the streets */
            int t = city_tile(nx + W.flow_x0, ny + W.flow_y0);
            int cost = city_is_road(t) ? 1 : t == T_TREE ? 4 : 2;
            W.flow[np] = (uint8_t)(d + cost > 254 ? 254 : d + cost);
            q[tail++] = (uint16_t)np;
        }
    }
}

bool police_sees(float x, float y)
{
    for (int i = 0; i < MAX_CARS; i++) {
        const car_t *c = &W.cars[i];
        if (!c->used || c->role != R_POLICE || c->hp <= 0 || !c->driver) continue;
        if (dist2(c->x, c->y, x, y) < 150.0f * 150.0f && city_los(c->x, c->y, x, y)) return true;
    }
    return false;
}

static void ai_chase(int i, float dt)
{
    car_t *c = &W.cars[i];
    float px = player_x(), py = player_y(), dx = px - c->x, dy = py - c->y, d = sqrtf(dx * dx + dy * dy);
    float ax, ay;
    bool direct = d < 110 && city_los(c->x, c->y, px, py);
    if (direct) {
        float pvx = W.in_car ? W.cars[W.car].vx : 0, pvy = W.in_car ? W.cars[W.car].vy : 0;
        float lead = clampf(d / 150, 0, 0.8f);
        ax = px + pvx * lead, ay = py + pvy * lead;
    } else {
        int tx = (int)c->x >> TSH, ty = (int)c->y >> TSH, best = flow_at(tx, ty), bx = tx, by = ty;
        for (int k = 0; k < 8; k++) {
            static const int8_t ox[8] = {0, 1, 0, -1, 1, 1, -1, -1}, oy[8] = {-1, 0, 1, 0, -1, 1, 1, -1};
            int nx = tx + ox[k], ny = ty + oy[k];
            if (k >= 4 && (!city_drivable(tx + ox[k], ty) || !city_drivable(tx, ty + oy[k]))) continue;
            int v = flow_at(nx, ny);
            if (v < best) { best = v; bx = nx; by = ny; }
        }
        if (best >= 254) ax = px, ay = py;
        else ax = bx * TS + TS / 2, ay = by * TS + TS / 2;
    }
    float ca = cosf(c->a), sa = sinf(c->a), vf = c->vx * ca + c->vy * sa;
    float err = angdiff(atan2f(ay - c->y, ax - c->x), c->a);
    if (c->back > 0) {
        c->back -= dt;
        c->thr = -1, c->steer = -clampf(err * 2, -1, 1), c->hand = false;
        return;
    }
    float vmax = MODELS[c->model].vmax * (W.heat >= 5 ? 1.1f : W.heat <= 1 ? 0.7f : 0.95f);
    float target = vmax * (fabsf(err) > 1.2f ? 0.35f : fabsf(err) > 0.6f ? 0.65f : 1.0f);
    if (direct && d < 34 && W.heat <= 1) target = fminf(target, 25);   /* heat 1: come and look */
    /* a stopped or slow player gets boxed in, not rammed: pull up alongside */
    float pv = W.in_car ? car_speed(&W.cars[W.car]) : 0;
    if (direct && d < 60 && pv < 35) target = fminf(target, fmaxf(0, (d - 18) * 1.5f) + pv);
    c->steer = clampf(err * 2.6f, -1, 1);
    c->thr = vf < target ? 1 : -0.4f;
    c->hand = fabsf(err) > 1.0f && vf > 70;
    if (fabsf(err) > 2.3f && vf < 15) c->thr = -1, c->steer = -c->steer;   /* turn round by backing up */
    if (fabsf(vf) < 4 && c->thr > 0) {
        c->stuck += dt;
        if (c->stuck > 1.2f) c->back = 0.8f, c->stuck = 0;
    } else {
        c->stuck = 0;
    }
}

/* Two cop cars across the road the player is heading down, out of sight. */
static void roadblock(void)
{
    if (!W.in_car) return;
    const car_t *p = &W.cars[W.car];
    float v = car_speed(p);
    if (v < 40) return;
    float ux = p->vx / v, uy = p->vy / v;
    for (int dist = 10; dist >= 7; dist--) {
        int tx = ((int)(p->x + ux * dist * TS)) >> TSH, ty = ((int)(p->y + uy * dist * TS)) >> TSH;
        for (int r = 0; r <= 2; r++)
            for (int oy = -r; oy <= r; oy++)
                for (int ox = -r; ox <= r; ox++) {
                    int x = tx + ox, y = ty + oy, f = city_info(x, y);
                    if (!city_is_road(city_tile(x, y)) || !(f & RI_LANE)) continue;
                    bool vert = (f & RI_V) != 0;
                    int px = x + (vert ? ((f & RI_DIR) == DIR_S ? 1 : -1) : 0);
                    int py = y + (vert ? 0 : ((f & RI_DIR) == DIR_W ? 1 : -1));
                    float wx = x * TS + TS / 2, wy = y * TS + TS / 2;
                    if (visible(wx, wy, 10) || !space_free(wx, wy, 30)) continue;
                    float a = vert ? 0 : PI_F / 2;
                    int a1 = car_spawn(M_POLICE, CC_WHITE, R_POLICE, wx, wy, a, 0);
                    int a2 = car_spawn(M_POLICE, CC_WHITE, R_POLICE, px * TS + TS / 2, py * TS + TS / 2, a + PI_F, 0);
                    if (a1 >= 0) W.cars[a1].ai = AI_BLOCK;
                    if (a2 >= 0) W.cars[a2].ai = AI_BLOCK;
                    plat_log("roadblock at %d,%d", x, y);
                    return;
                }
    }
}

void police_update(float dt)
{
    W.seen = police_sees(player_x(), player_y());
    int chasing = 0;
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *c = &W.cars[i];
        if (!c->used || c->role != R_POLICE || c->hp <= 0 || !c->driver) continue;
        if (W.heat == 0) {
            if (c->ai != AI_LANE) { c->ai = AI_LANE; lane_resync(c); }
            continue;
        }
        float d2 = dist2(c->x, c->y, player_x(), player_y());
        if (c->ai == AI_LANE && d2 < 220.0f * 220.0f) c->ai = AI_CHASE;
        if (c->ai == AI_BLOCK && d2 < 50.0f * 50.0f) c->ai = AI_CHASE;
        if (c->ai == AI_CHASE) chasing++;
    }
    if (W.heat == 0) return;
    W.spawn_t -= dt;
    if (chasing < W.heat && W.spawn_t <= 0) {
        int m = W.heat >= 4 && rndi(3) == 0 ? M_RIOT : M_POLICE;
        int i = car_spawn_lane(m, m == M_RIOT ? CC_BLACK : CC_WHITE, R_POLICE, 10, 16);
        if (i >= 0) {
            W.cars[i].ai = AI_CHASE;
            W.spawn_t = 1.5f;
        }
    }
    W.block_t -= dt;
    if (W.heat >= 3 && W.block_t <= 0) {
        roadblock();
        W.block_t = 16;
    }
}

/* ------------------------------------------------------------------ physics */

static void car_physics(car_t *c, float dt)
{
    const model_t *M = &MODELS[c->model];
    float ca = cosf(c->a), sa = sinf(c->a);
    float vf = c->vx * ca + c->vy * sa, vr = -c->vx * sa + c->vy * ca;
    float thr = c->hp > 0 ? c->thr : 0;
    float vmax = M->vmax * (c->role == R_POLICE && W.heat >= 5 ? 1.1f : 1.0f);
    bool rough = city_rough((int)c->x >> TSH, (int)c->y >> TSH);   /* among trees: slow going */
    if (rough) vmax *= 0.35f;
    if (thr > 0) {
        if (vf < -2) vf += 260 * thr * dt;
        else vf += M->accel * thr * dt * fmaxf(0, 1 - (vf / vmax) * (vf / vmax));
    } else if (thr < 0) {
        if (vf > 2) vf += 260 * thr * dt;
        else if (vf > -vmax * 0.35f) vf += M->accel * 0.7f * thr * dt;
    } else {
        float d = (c->hand ? 90 : 30) * dt;
        vf = fabsf(vf) <= d ? 0 : vf - copysignf(d, vf);
    }
    vf -= vf * (rough ? 1.6f : 0.05f) * dt;   /* air (top speed lands near vmax), or undergrowth */
    /* sideways grip, capped so hard turns skid */
    float g = c->hand ? 2.2f : M->grip;
    float dv = vr * (1 - expf(-g * dt)), cap = 250 * dt;
    if (fabsf(dv) > cap) dv = copysignf(cap, dv);
    vr -= dv;
    c->skid = fabsf(vr);
    /* steering */
    float lock = 0.66f / (1 + fabsf(vf) / 40);
    float yaw = vf * tanf(c->steer * lock) / (M->len * 0.62f);
    if (c->hand) yaw *= 1.5f;
    c->a += yaw * dt;
    if (c->a > PI_F) c->a -= 2 * PI_F;
    if (c->a < -PI_F) c->a += 2 * PI_F;
    c->vx = vf * ca - vr * sa;
    c->vy = vf * sa + vr * ca;
    c->x += c->vx * dt;
    c->y += c->vy * dt;
}

static void hit_sound(int i, int j, float impact)
{
    float px = player_x(), py = player_y();
    bool near = dist2(W.cars[i].x, W.cars[i].y, px, py) < 120.0f * 120.0f;
    if (!near) return;
    if (impact > 55) {
        plat_sfx(SFX_CRASH);
        if ((W.in_car && (i == W.car || j == W.car))) W.shake = fminf(4, impact / 30);
    } else if (impact > 22) {
        plat_sfx(SFX_BUMP);
    }
}

static void collide_world(int i)
{
    car_t *c = &W.cars[i];
    const model_t *M = &MODELS[c->model];
    float r = M->wid * 0.5f + 0.5f, off = M->len * 0.5f - r;
    for (int k = -1; k <= 1; k += 2) {
        float cx = c->x + cosf(c->a) * off * k, cy = c->y + sinf(c->a) * off * k;
        int x0 = (int)floorf((cx - r) / TS), x1 = (int)floorf((cx + r) / TS);
        int y0 = (int)floorf((cy - r) / TS), y1 = (int)floorf((cy + r) / TS);
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++) {
                if (city_drivable(tx, ty)) continue;
                float qx = clampf(cx, tx * TS, tx * TS + TS), qy = clampf(cy, ty * TS, ty * TS + TS);
                float dx = cx - qx, dy = cy - qy, d2 = dx * dx + dy * dy;
                if (d2 >= r * r) continue;
                float d = sqrtf(d2), nx, ny;
                if (d < 1e-3f) {   /* centre inside the tile: push out the nearest side */
                    float ex = cx - (tx * TS + TS / 2), ey = cy - (ty * TS + TS / 2);
                    if (fabsf(ex) > fabsf(ey)) nx = ex > 0 ? 1 : -1, ny = 0;
                    else nx = 0, ny = ey > 0 ? 1 : -1;
                    d = 0;
                } else {
                    nx = dx / d, ny = dy / d;
                }
                float pen = r - d;
                if (W.in_car && i == W.car) W.blocked_t = W.t;
                c->x += nx * pen, c->y += ny * pen;
                cx += nx * pen, cy += ny * pen;
                float vn = c->vx * nx + c->vy * ny;
                if (vn < 0) {
                    c->vx -= 1.3f * vn * nx;
                    c->vy -= 1.3f * vn * ny;
                    float impact = -vn;
                    /* a glancing blow turns the car along the wall */
                    float side = -sinf(c->a) * nx + cosf(c->a) * ny;
                    c->a += k * side * impact * 0.0025f;
                    if (impact > 30) car_damage(i, (impact - 30) * 0.6f / M->mass, -1);
                    if (impact > 25 && dist2(c->x, c->y, player_x(), player_y()) < 100.0f * 100.0f) {
                        if (impact > 60) fx_add(FX_SPARK, cx - nx * r, cy - ny * r, 0.3f, 0);
                        hit_sound(i, i, impact);
                    }
                }
            }
    }
}

/* car i is the takedown target and j is the player's car */
static bool takedown_hit(int i, int j)
{
    return W.job.type == J_TAKEDOWN && i == W.job.car && W.in_car && j == W.car;
}

static void collide_cars(void)
{
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *a = &W.cars[i];
        if (!a->used) continue;
        const model_t *Ma = &MODELS[a->model];
        float ra = Ma->wid * 0.5f + 0.5f, oa = Ma->len * 0.5f - ra;
        for (int j = i + 1; j < MAX_CARS; j++) {
            car_t *b = &W.cars[j];
            if (!b->used) continue;
            if (fabsf(a->x - b->x) + fabsf(a->y - b->y) > 40) continue;
            const model_t *Mb = &MODELS[b->model];
            float rb = Mb->wid * 0.5f + 0.5f, ob = Mb->len * 0.5f - rb;
            for (int ka = -1; ka <= 1; ka += 2)
                for (int kb = -1; kb <= 1; kb += 2) {
                    float ax = a->x + cosf(a->a) * oa * ka, ay = a->y + sinf(a->a) * oa * ka;
                    float bx = b->x + cosf(b->a) * ob * kb, by = b->y + sinf(b->a) * ob * kb;
                    float dx = bx - ax, dy = by - ay, d2 = dx * dx + dy * dy, rr = ra + rb;
                    if (d2 >= rr * rr || d2 < 1e-6f) continue;
                    float d = sqrtf(d2), nx = dx / d, ny = dy / d, pen = rr - d;
                    float ma = Ma->mass * (a->role == R_PARKED || a->role == R_WRECK ? 1.5f : 1);
                    float mb = Mb->mass * (b->role == R_PARKED || b->role == R_WRECK ? 1.5f : 1);
                    float wa = mb / (ma + mb), wb = ma / (ma + mb);
                    a->x -= nx * pen * wa, a->y -= ny * pen * wa;
                    b->x += nx * pen * wb, b->y += ny * pen * wb;
                    /* the player's car up against something other than the job's target */
                    if (W.in_car && (i == W.car || j == W.car) && (i == W.car ? j : i) != W.job.car) W.blocked_t = W.t;
                    float rel = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
                    if (rel >= 0) continue;
                    /* who drove into whom, before the bounce: closing speed of each along the normal */
                    float close_a = a->vx * nx + a->vy * ny, close_b = -(b->vx * nx + b->vy * ny);
                    float jimp = -1.35f * rel / (1 / ma + 1 / mb);
                    a->vx -= nx * jimp / ma, a->vy -= ny * jimp / ma;
                    b->vx += nx * jimp / mb, b->vy += ny * jimp / mb;
                    /* off-centre hits spin the car */
                    a->a += ka * (-sinf(a->a) * nx + cosf(a->a) * ny) * jimp / ma * 0.002f;
                    b->a -= kb * (-sinf(b->a) * nx + cosf(b->a) * ny) * jimp / mb * 0.002f;
                    float impact = -rel;
                    if (impact > 15) {
                        /* a takedown target is a lemon: the player's rams count extra */
                        float ka2 = takedown_hit(i, j) ? 2.5f : 1, kb2 = takedown_hit(j, i) ? 2.5f : 1;
                        car_damage(i, (impact - 15) * 0.5f * mb / (ma + mb) * 2 / Ma->mass * ka2, j);
                        car_damage(j, (impact - 15) * 0.5f * ma / (ma + mb) * 2 / Mb->mass * kb2, i);
                    }
                    if (impact > 60) fx_add(FX_SPARK, (ax + bx) / 2, (ay + by) / 2, 0.3f, 0);
                    hit_sound(i, j, impact);
                    /* traffic the player bumps stops for a moment; a fleeing target only briefly */
                    if (W.in_car && impact > 15 && (i == W.car || j == W.car)) {
                        car_t *o = i == W.car ? b : a;
                        if (o->role == R_TRAFFIC) o->stun = 2.5f;
                        else if (o->role == R_TARGET) o->stun = W.job.type == J_TAKEDOWN ? 0.6f : 3.0f;
                    }
                    /* the player ramming a cop is a crime; a parked car with nobody in it is not */
                    if (W.in_car && impact > 20 && W.ram_cool <= 0) {
                        int other = i == W.car ? j : j == W.car ? i : -1;
                        float mine = i == W.car ? close_a : close_b, theirs = i == W.car ? close_b : close_a;
                        if (other >= 0 && W.cars[other].role == R_POLICE && W.cars[other].driver && mine > 25 &&
                            mine > theirs + 10) {
                            game_crime(CR_RAM_COP, W.cars[other].x, W.cars[other].y);
                            W.ram_cool = 3;
                        }
                    }
                }
        }
    }
}

void car_damage(int i, float hp, int by)
{
    car_t *c = &W.cars[i];
    if (hp <= 0 || c->role == R_WRECK || c->fire > 0) return;
    if (W.god && W.in_car && W.car == i) return;
    c->hp -= hp;
    if (c->hp <= 0) {
        c->hp = 0;
        c->fire = 3.5f;
        game_car_wrecked(i, by);
    }
}

void car_explode(int i)
{
    car_t *c = &W.cars[i];
    fx_add(FX_BOOM, c->x, c->y, 0.7f, 0);
    if (dist2(c->x, c->y, player_x(), player_y()) < 200.0f * 200.0f) {
        plat_sfx(SFX_BOOM);
        W.shake = 5;
    }
    c->role = R_WRECK;
    c->driver = 0;
    c->fire = 0;
    c->hp = -1;
    c->vx *= 0.3f, c->vy *= 0.3f;
    for (int j = 0; j < MAX_CARS; j++) {
        car_t *o = &W.cars[j];
        if (j == i || !o->used) continue;
        float d = sqrtf(dist2(o->x, o->y, c->x, c->y));
        if (d < 36) {
            car_damage(j, 70 * (1 - d / 36), i);
            float k = (36 - d) * 3 / fmaxf(d, 1);
            o->vx += (o->x - c->x) * k, o->vy += (o->y - c->y) * k;
        }
    }
    for (int j = 0; j < MAX_PEDS; j++) {
        ped_t *p = &W.peds[j];
        if (p->used && dist2(p->x, p->y, c->x, c->y) < 34 * 34) {
            p->state = PS_DOWN, p->t = 3;
            p->vx = (p->x - c->x) * 3, p->vy = (p->y - c->y) * 3;
        }
    }
    if (!W.in_car && dist2(W.px, W.py, c->x, c->y) < 30 * 30) game_player_hit(60);
    if (W.in_car && W.car == i) game_player_hit(999);
}

/* ------------------------------------------------------------------ people */

static bool ped_ground(float x, float y)
{
    int t = city_tile((int)x >> TSH, (int)y >> TSH);
    return t == T_WALK || t == T_PLAZA || t == T_PAD || t == T_SAND || t == T_DOCK || t == T_LOT;
}

static void peds_step(float dt)
{
    float px = player_x(), py = player_y();
    int n = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        ped_t *p = &W.peds[i];
        if (!p->used) continue;
        if (dist2(p->x, p->y, px, py) > 20.0f * TS * 20.0f * TS && !visible(p->x, p->y, 8)) { p->used = 0; continue; }
        n++;
        p->t -= dt;
        float spd = 0;
        switch (p->state) {
        case PS_WALK: spd = 13; break;
        case PS_FLEE: spd = 40; if (p->t <= 0) { p->state = PS_WALK; p->a = roundf(p->a / (PI_F / 2)) * (PI_F / 2); } break;
        case PS_DIVE:
            if (p->t <= 0) { p->state = PS_FLEE; p->t = 1.2f; p->a = atan2f(p->vy, p->vx); }
            break;
        case PS_DOWN:
            if (p->t <= 0) { p->state = PS_WALK; p->a = rndi(4) * (PI_F / 2); }
            break;
        }
        float nx, ny;
        if (p->state == PS_DIVE || p->state == PS_DOWN) {
            float k = expf(-(p->state == PS_DOWN ? 5.0f : 2.0f) * dt);
            p->vx *= k, p->vy *= k;
            nx = p->x + p->vx * dt, ny = p->y + p->vy * dt;
            if (city_solid_at(nx, ny)) p->vx = -p->vx * 0.3f, p->vy = -p->vy * 0.3f, nx = p->x, ny = p->y;
        } else {
            nx = p->x + cosf(p->a) * spd * dt, ny = p->y + sinf(p->a) * spd * dt;
            float lx = p->x + cosf(p->a) * 6, ly = p->y + sinf(p->a) * 6;
            bool ok = p->state == PS_FLEE ? !city_solid_at(lx, ly) : ped_ground(lx, ly);
            if (!ok) {
                /* turn: a random side first, else back */
                int s = rndi(2) ? 1 : -1;
                float a0 = roundf(p->a / (PI_F / 2)) * (PI_F / 2);
                float tries[3] = {a0 + s * PI_F / 2, a0 - s * PI_F / 2, a0 + PI_F};
                for (int k = 0; k < 3; k++) {
                    float tx = p->x + cosf(tries[k]) * 8, ty = p->y + sinf(tries[k]) * 8;
                    if (p->state == PS_FLEE ? !city_solid_at(tx, ty) : ped_ground(tx, ty)) { p->a = tries[k]; break; }
                }
                nx = p->x, ny = p->y;
            }
            p->step += spd * dt;
        }
        p->x = nx, p->y = ny;
        if (p->state == PS_DOWN) continue;
        /* cars: dive out of the way, or get knocked down */
        for (int j = 0; j < MAX_CARS; j++) {
            const car_t *c = &W.cars[j];
            if (!c->used) continue;
            float dx = p->x - c->x, dy = p->y - c->y;
            if (fabsf(dx) + fabsf(dy) > 60) continue;
            float v = car_speed(c);
            float r = MODELS[c->model].len * 0.5f + 2;
            if (dx * dx + dy * dy < r * r) {
                /* inside the car's length circle: check the real box */
                float ca = cosf(c->a), sa = sinf(c->a), lu = dx * ca + dy * sa, lv = -dx * sa + dy * ca;
                if (fabsf(lu) < MODELS[c->model].len * 0.5f + 2 && fabsf(lv) < MODELS[c->model].wid * 0.5f + 2) {
                    if (v > 18) {
                        p->state = PS_DOWN, p->t = 2.5f;
                        p->vx = c->vx * 0.8f + (rndf() - 0.5f) * 30, p->vy = c->vy * 0.8f + (rndf() - 0.5f) * 30;
                        game_ped_hit(j);
                    } else {
                        float s = lv >= 0 ? 1 : -1;
                        p->x += -sa * s * 1.5f, p->y += ca * s * 1.5f;
                    }
                    break;
                }
            }
            if (v < 25 || p->state == PS_DIVE) continue;
            float ux = c->vx / v, uy = c->vy / v, along = dx * ux + dy * uy, lat = -dx * uy + dy * ux;
            if (along > 0 && along < 45 && fabsf(lat) < MODELS[c->model].wid * 0.5f + 7) {
                float s = lat >= 0 ? 1 : -1;
                p->state = PS_DIVE, p->t = 0.35f;
                p->vx = -uy * s * 75, p->vy = ux * s * 75;
                break;
            }
        }
    }
    s_ped_t -= dt;
    if (n < PEDS_N && s_ped_t <= 0) {
        s_ped_t = 0.3f;
        int x, y;
        if (city_random_walk((int)px >> TSH, (int)py >> TSH, 6, 12, plat_rand, &x, &y)) {
            float wx = x * TS + 2 + rndi(12), wy = y * TS + 2 + rndi(12);
            if (!visible(wx, wy, 6)) ped_spawn(wx, wy, PS_WALK);
        }
    }
}

/* ------------------------------------------------------------------ step */

void cars_reset(void)
{
    memset(W.cars, 0, sizeof(W.cars));
    memset(W.peds, 0, sizeof(W.peds));
    memset(W.fx, 0, sizeof(W.fx));
    W.flow_px = W.flow_py = -1000;
    s_spawn_t = s_ped_t = 0;
}

void cars_step(float dt)
{
    for (int i = 0; i < MAX_CARS; i++) {
        car_t *c = &W.cars[i];
        if (!c->used) continue;
        if (c->hp > 0) {
            switch (c->role) {
            case R_TRAFFIC: ai_lane(i, dt, CRUISE, false); break;
            case R_TARGET:
                if (W.in_car && W.car == i) break;
                if (W.job.type == J_TAKEDOWN && dist2(c->x, c->y, player_x(), player_y()) < 110.0f * 110.0f)
                    ai_lane(i, dt, MODELS[c->model].vmax * 0.8f, true);
                else
                    ai_lane(i, dt, CRUISE, false);
                break;
            case R_POLICE:
                if (!c->driver) { c->thr = 0, c->steer = 0, c->hand = true; break; }
                if (c->ai == AI_CHASE) ai_chase(i, dt);
                else if (c->ai == AI_BLOCK) c->thr = 0, c->steer = 0, c->hand = true;
                else ai_lane(i, dt, CRUISE, false);
                break;
            case R_PLAYER: break;   /* game.c sets the controls */
            default: c->thr = 0, c->steer = 0, c->hand = true; break;
            }
        }
        if (W.in_car && W.car == i) {
            /* the player's car is driven from game.c whatever its role */
        }
        car_physics(c, dt);
        collide_world(i);
        if (c->fire > 0) {
            c->fire -= dt;
            c->smoke -= dt;
            if (c->smoke <= 0) { fx_add(FX_SMOKE, c->x, c->y, 1.0f, 1); c->smoke = 0.15f; }
            if (c->fire <= 0) car_explode(i);
        } else if (c->hp > 0 && c->hp < MODELS[c->model].hp * 0.35f) {
            c->smoke -= dt;
            if (c->smoke <= 0) { fx_add(FX_SMOKE, c->x, c->y, 0.9f, 0); c->smoke = 0.35f; }
        }
    }
    collide_cars();
    peds_step(dt);
    for (int i = 0; i < MAX_FX; i++) {
        fx_t *f = &W.fx[i];
        if (!f->used) continue;
        f->t += dt;
        if (f->kind == FX_SMOKE || f->kind == FX_TEXT) f->y -= dt * 10;
        if (f->t >= f->life) f->used = 0;
    }
    s_spawn_t -= dt;
    if (s_spawn_t <= 0 && W.mode != MODE_DOWN) {
        s_spawn_t = 0.25f;
        traffic_spawn();
    }
    if (W.ram_cool > 0) W.ram_cool -= dt;
}

// Mini GP courses & terrain generator: 4 themed closed-loop circuits rasterized from smooth
// arc-length-resampled Catmull-Rom splines onto a 128x128 tile grid (2048x2048 world).
#include "track.h"

#include <math.h>
#include <string.h>
#include "game_int.h"

const course_spec_t COURSES[COURSE_COUNT] = {
    [COURSE_SUNNY] = {
        .name = "SUNNY LOOP", .terrain = "GRASS + ASPHALT",
        .tip = "FAST SWEEPERS & BOOSTS",
        .theme = TER_GRASS, .road_surface = TT_ROAD, .base_grip = 100, .offroad_pen = 62,
    },
    [COURSE_DUST] = {
        .name = "DUST CANYON", .terrain = "SAND + DIRT",
        .tip = "SLIDY DIRT & MUD CUTS",
        .theme = TER_DESERT, .road_surface = TT_ROAD, .base_grip = 76, .offroad_pen = 56,
    },
    [COURSE_FROST] = {
        .name = "FROST FJORD", .terrain = "SNOW + ICE",
        .tip = "DRIFT ON BLUE ICE",
        .theme = TER_ICE, .road_surface = TT_ICE, .base_grip = 48, .offroad_pen = 58,
    },
    [COURSE_NEON] = {
        .name = "NEON DOCKS", .terrain = "NIGHT HARBOR",
        .tip = "PRO CHICANES & TURBO",
        .theme = TER_NIGHT, .road_surface = TT_ROAD, .base_grip = 96, .offroad_pen = 54,
    },
};

track_t T;

typedef struct { float x, y, w; } ctrl_t;

/* Control points in tile units (14..114 inside 128x128 grid). Clockwise order,
 * segment 0 -> 1 is the wide start/finish straight heading East (+X). */
static const ctrl_t C_SUNNY[12] = {
    {42, 98, 4.4f}, {84, 98, 4.4f}, {106, 86, 4.2f}, {108, 56, 4.0f},
    {96, 30, 4.0f}, {74, 24, 3.8f}, {58, 44, 3.8f},  {40, 26, 4.0f},
    {22, 34, 4.2f}, {20, 62, 4.2f}, {22, 86, 4.3f},  {30, 96, 4.4f},
};

static const ctrl_t C_DUST[12] = {
    {36, 102, 4.5f}, {76, 102, 4.4f}, {106, 92, 4.0f}, {102, 66, 3.9f},
    {76, 62, 3.8f},  {98, 40, 3.9f},  {92, 22, 4.0f},  {56, 22, 4.1f},
    {26, 30, 4.1f},  {24, 56, 4.0f},  {42, 74, 3.9f},  {22, 90, 4.3f},
};

static const ctrl_t C_FROST[12] = {
    {44, 100, 4.4f}, {88, 100, 4.4f}, {108, 82, 4.2f}, {104, 48, 4.4f},
    {86, 24, 4.4f},  {64, 36, 3.9f},  {52, 58, 3.8f},  {34, 40, 4.0f},
    {20, 26, 4.1f},  {18, 56, 4.1f},  {20, 84, 4.2f},  {30, 98, 4.4f},
};

static const ctrl_t C_NEON[14] = {
    {38, 102, 4.4f}, {88, 102, 4.4f}, {108, 90, 4.0f}, {108, 66, 3.8f},
    {88, 58, 3.7f},  {106, 40, 3.8f}, {98, 22, 3.9f},  {66, 22, 4.0f},
    {42, 22, 4.0f},  {22, 32, 3.9f},  {24, 54, 3.8f},  {44, 66, 3.7f},
    {22, 80, 3.9f},  {24, 96, 4.2f},
};

static void course_ctrl(int course, const ctrl_t **pts, int *n)
{
    switch (course % COURSE_COUNT) {
    case COURSE_DUST:  *pts = C_DUST;  *n = 12; break;
    case COURSE_FROST: *pts = C_FROST; *n = 12; break;
    case COURSE_NEON:  *pts = C_NEON;  *n = 14; break;
    default:           *pts = C_SUNNY; *n = 12; break;
    }
}

/* Closed Catmull-Rom spline evaluation at u in [0, n) */
static void catmull(const ctrl_t *P, int n, float u, float *ox, float *oy, float *ow)
{
    while (u < 0) u += n;
    while (u >= n) u -= n;
    int i1 = (int)floorf(u) % n;
    float t = u - floorf(u);
    int i0 = (i1 + n - 1) % n;
    int i2 = (i1 + 1) % n;
    int i3 = (i1 + 2) % n;
    float t2 = t * t, t3 = t2 * t;
    float c0 = -0.5f * t3 + t2 - 0.5f * t;
    float c1 = 1.5f * t3 - 2.5f * t2 + 1.0f;
    float c2 = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
    float c3 = 0.5f * t3 - 0.5f * t2;
    *ox = (c0 * P[i0].x + c1 * P[i1].x + c2 * P[i2].x + c3 * P[i3].x) * TS;
    *oy = (c0 * P[i0].y + c1 * P[i1].y + c2 * P[i2].y + c3 * P[i3].y) * TS;
    *ow = (c0 * P[i0].w + c1 * P[i1].w + c2 * P[i2].w + c3 * P[i3].w) * TS;
}

static void build_waypoints(int course, wp_t out_wp[TRACK_WP])
{
    const ctrl_t *P = NULL;
    int n = 0;
    course_ctrl(course, &P, &n);

    /* Dense arc-length table for uniform waypoint spacing */
    enum { DENSE = 512 };
    static float sx[DENSE + 1], sy[DENSE + 1], sw[DENSE + 1], sl[DENSE + 1];
    sl[0] = 0;
    for (int i = 0; i <= DENSE; i++) {
        float u = (float)i * n / DENSE;
        catmull(P, n, u, &sx[i], &sy[i], &sw[i]);
        if (i > 0) {
            float dx = sx[i] - sx[i - 1], dy = sy[i] - sy[i - 1];
            sl[i] = sl[i - 1] + sqrtf(dx * dx + dy * dy);
        }
    }
    float total = sl[DENSE];
    int j = 0;
    for (int k = 0; k < TRACK_WP; k++) {
        float target = total * k / TRACK_WP;
        while (j + 1 < DENSE && sl[j + 1] < target) j++;
        float seg = sl[j + 1] - sl[j];
        float f = seg > 1e-4f ? (target - sl[j]) / seg : 0.0f;
        out_wp[k].x = sx[j] + (sx[j + 1] - sx[j]) * f;
        out_wp[k].y = sy[j] + (sy[j + 1] - sy[j]) * f;
        out_wp[k].half_w = sw[j] + (sw[j + 1] - sw[j]) * f;
    }
    for (int k = 0; k < TRACK_WP; k++) {
        const wp_t *a = &out_wp[(k + TRACK_WP - 1) % TRACK_WP];
        const wp_t *b = &out_wp[(k + 1) % TRACK_WP];
        float dx = b->x - a->x, dy = b->y - a->y;
        float len = sqrtf(dx * dx + dy * dy) + 1e-5f;
        out_wp[k].dir = atan2f(dy, dx);
        /* Right normal in screen coordinates (x right, y down): (-dy, dx) */
        out_wp[k].nx = -dy / len;
        out_wp[k].ny = dx / len;
    }
}

static void paint_disc(int cx, int cy, int r, uint8_t tt, bool only_offroad)
{
    for (int dy = -r; dy <= r; dy++) {
        int ty = cy + dy;
        if (ty < 2 || ty >= MAP_N - 2) continue;
        for (int dx = -r; dx <= r; dx++) {
            int tx = cx + dx;
            if (tx < 2 || tx >= MAP_N - 2) continue;
            if (dx * dx + dy * dy > r * r) continue;
            if (only_offroad && T.tiles[ty][tx] != TT_OFFROAD) continue;
            T.tiles[ty][tx] = tt;
        }
    }
}

static void paint_shortcut(float x0, float y0, float x1, float y1, int rad_tiles)
{
    int steps = 28;
    for (int i = 0; i <= steps; i++) {
        float f = (float)i / steps;
        int tx = (int)((x0 + (x1 - x0) * f) / TS);
        int ty = (int)((y0 + (y1 - y0) * f) / TS);
        paint_disc(tx, ty, rad_tiles, TT_SHORTCUT, true);
    }
}

static void paint_boost_pad(int wp_idx, float lat_off)
{
    const wp_t *w = &T.wp[wp_idx % TRACK_WP];
    float cx = w->x + w->nx * lat_off;
    float cy = w->y + w->ny * lat_off;
    float ca = cosf(w->dir), sa = sinf(w->dir);
    uint8_t qdir = (uint8_t)(((int)lroundf((w->dir / (2 * PI_F)) * 16.0f) + 16) & 15);
    for (int along = -1; along <= 1; along++) {
        for (int side = -1; side <= 1; side++) {
            float px = cx + ca * (along * 12.0f) + w->nx * (side * 10.0f);
            float py = cy + sa * (along * 12.0f) + w->ny * (side * 10.0f);
            int tx = clampi((int)(px / TS), 2, MAP_N - 3);
            int ty = clampi((int)(py / TS), 2, MAP_N - 3);
            if (T.tiles[ty][tx] == TT_ROAD || T.tiles[ty][tx] == TT_ICE || T.tiles[ty][tx] == TT_SHORTCUT) {
                T.tiles[ty][tx] = TT_BOOST;
                T.boost_dir[ty][tx] = qdir;
            }
        }
    }
}

static void bake_minimap(const uint8_t tiles[MAP_N][MAP_N], uint8_t out[MINIMAP_N][MINIMAP_N])
{
    memset(out, 0, MINIMAP_N * MINIMAP_N);
    int step = MAP_N / MINIMAP_N;
    for (int my = 0; my < MINIMAP_N; my++) {
        for (int mx = 0; mx < MINIMAP_N; mx++) {
            uint8_t best = 0;
            for (int dy = 0; dy < step; dy++) {
                for (int dx = 0; dx < step; dx++) {
                    uint8_t tt = tiles[my * step + dy][mx * step + dx];
                    if (tt == TT_START) best = 2;
                    else if (tt == TT_BOOST && best < 2) best = 3;
                    else if ((tt == TT_ROAD || tt == TT_ICE || tt == TT_CURB) && best == 0) best = 1;
                }
            }
            out[my][mx] = best;
        }
    }
}

void track_build(int course)
{
    course = ((course % COURSE_COUNT) + COURSE_COUNT) % COURSE_COUNT;
    memset(&T, 0, sizeof(T));
    T.course = (uint8_t)course;
    build_waypoints(course, T.wp);

    /* Fill entire grid with solid outer walls, then carve generous off-road apron + road */
    memset(T.tiles, TT_WALL, sizeof(T.tiles));

    /* Compute minimum distance from every tile to the track centerline (piecewise segments) */
    for (int ty = 2; ty < MAP_N - 2; ty++) {
        float py = ty * TS + TS * 0.5f;
        for (int tx = 2; tx < MAP_N - 2; tx++) {
            float px = tx * TS + TS * 0.5f;
            float best_d2 = 1e18f;
            float best_hw = 64.0f;
            int best_wp = 0;
            for (int k = 0; k < TRACK_WP; k++) {
                const wp_t *a = &T.wp[k];
                const wp_t *b = &T.wp[(k + 1) % TRACK_WP];
                float vx = b->x - a->x, vy = b->y - a->y;
                float l2 = vx * vx + vy * vy + 1e-4f;
                float u = clampf(((px - a->x) * vx + (py - a->y) * vy) / l2, 0.0f, 1.0f);
                float qx = a->x + vx * u, qy = a->y + vy * u;
                float d2 = (px - qx) * (px - qx) + (py - qy) * (py - qy);
                if (d2 < best_d2) {
                    best_d2 = d2;
                    best_hw = a->half_w + (b->half_w - a->half_w) * u;
                    best_wp = k;
                }
            }
            float d = sqrtf(best_d2);
            if (d <= best_hw - 6.0f) {
                /* Frost Fjord features wide blue ice sweepers on segments 12..34 and 46..56 */
                bool icy = (course == COURSE_FROST) && ((best_wp >= 10 && best_wp <= 34) || (best_wp >= 46 && best_wp <= 56));
                T.tiles[ty][tx] = icy ? TT_ICE : TT_ROAD;
            } else if (d <= best_hw + 5.0f) {
                T.tiles[ty][tx] = TT_CURB;
            } else if (d <= best_hw + 84.0f) {
                T.tiles[ty][tx] = TT_OFFROAD;
            } else {
                T.tiles[ty][tx] = TT_WALL;
            }
        }
    }

    /* Course-specific risk/reward shortcuts across off-road aprons */
    if (course == COURSE_SUNNY) {
        paint_shortcut(T.wp[33].x, T.wp[33].y, T.wp[40].x, T.wp[40].y, 2);
    } else if (course == COURSE_DUST) {
        paint_shortcut(T.wp[22].x, T.wp[22].y, T.wp[29].x, T.wp[29].y, 2);
        paint_shortcut(T.wp[50].x, T.wp[50].y, T.wp[57].x, T.wp[57].y, 2);
    } else if (course == COURSE_FROST) {
        paint_shortcut(T.wp[30].x, T.wp[30].y, T.wp[38].x, T.wp[38].y, 2);
    } else {
        paint_shortcut(T.wp[18].x, T.wp[18].y, T.wp[25].x, T.wp[25].y, 2);
    }

    /* Checkered start/finish line across waypoint 2 (so grid behind it sits cleanly on wp 0..1) */
    const wp_t *sf = &T.wp[3];
    for (int side = -5; side <= 5; side++) {
        for (int along = 0; along <= 1; along++) {
            float px = sf->x + cosf(sf->dir) * (along * 12.0f) + sf->nx * (side * 12.0f);
            float py = sf->y + sinf(sf->dir) * (along * 12.0f) + sf->ny * (side * 12.0f);
            int tx = clampi((int)(px / TS), 2, MAP_N - 3);
            int ty = clampi((int)(py / TS), 2, MAP_N - 3);
            if (T.tiles[ty][tx] == TT_ROAD || T.tiles[ty][tx] == TT_ICE) T.tiles[ty][tx] = TT_START;
        }
    }

    /* Directional Boost Pads placed at corner exits and fast straights */
    static const int BOOST_WP[COURSE_COUNT][5] = {
        [COURSE_SUNNY] = {10, 22, 36, 48, 58},
        [COURSE_DUST]  = {9,  20, 34, 46, 56},
        [COURSE_FROST] = {11, 24, 37, 50, 59},
        [COURSE_NEON]  = {8,  19, 32, 45, 57},
    };
    for (int i = 0; i < 5; i++) {
        float lat = (i & 1) ? 14.0f : -14.0f;
        paint_boost_pad(BOOST_WP[course][i], lat);
    }

    /* Spinning '?' Item Box rows (4 sets of 3 boxes across track = 12 boxes!) */
    static const int BOX_WP[4] = {13, 28, 43, 55};
    T.nibox = 0;
    for (int g = 0; g < 4; g++) {
        const wp_t *w = &T.wp[BOX_WP[g]];
        for (int s = -1; s <= 1; s++) {
            if (T.nibox >= MAX_IBOX) break;
            float lat = s * 22.0f;
            T.ibox[T.nibox].x = w->x + w->nx * lat;
            T.ibox[T.nibox].y = w->y + w->ny * lat;
            T.ibox[T.nibox].cool = 0;
            T.nibox++;
        }
    }

    /* Deterministic course-themed scenery props outside the road */
    T.nprops = 0;
    uint32_t h = (uint32_t)(0x51A7u + course * 9973u);
    for (int tries = 0; tries < 500 && T.nprops < MAX_PROPS; tries++) {
        h = h * 1664525u + 1013904223u;
        int tx = 6 + (int)((h >> 16) % (MAP_N - 12));
        h = h * 1664525u + 1013904223u;
        int ty = 6 + (int)((h >> 16) % (MAP_N - 12));
        if (T.tiles[ty][tx] != TT_OFFROAD) continue;
        /* Keep props at least 2 tiles away from road/curb/shortcut so they never block racing lines */
        bool clear = true;
        for (int oy = -2; oy <= 2 && clear; oy++)
            for (int ox = -2; ox <= 2 && clear; ox++)
                if (T.tiles[ty + oy][tx + ox] != TT_OFFROAD && T.tiles[ty + oy][tx + ox] != TT_WALL) clear = false;
        if (!clear) continue;
        int16_t px = (int16_t)(tx * TS + TS / 2);
        int16_t py = (int16_t)(ty * TS + TS / 2);
        for (int i = 0; i < T.nprops && clear; i++) {
            int dx = px - T.props[i].x, dy = py - T.props[i].y;
            if (dx * dx + dy * dy < 56 * 56) clear = false;
        }
        if (!clear) continue;
        T.props[T.nprops].x = px;
        T.props[T.nprops].y = py;
        T.props[T.nprops].kind = (uint8_t)((h >> 24) & 1);
        T.nprops++;
    }

    bake_minimap(T.tiles, T.minimap);
}

void track_preview_minimap(int course, uint8_t out[MINIMAP_N][MINIMAP_N])
{
    wp_t wps[TRACK_WP];
    build_waypoints(course, wps);
    memset(out, 0, MINIMAP_N * MINIMAP_N);
    for (int k = 0; k < TRACK_WP; k++) {
        int mx = clampi((int)(wps[k].x * MINIMAP_N / WORLD_SZ), 1, MINIMAP_N - 2);
        int my = clampi((int)(wps[k].y * MINIMAP_N / WORLD_SZ), 1, MINIMAP_N - 2);
        uint8_t v = (k == 3) ? 2 : 1;
        out[my][mx] = v;
        if (out[my][mx + 1] == 0) out[my][mx + 1] = 1;
        if (out[my + 1][mx] == 0) out[my + 1][mx] = 1;
    }
}

uint8_t track_tile_at(float wx, float wy)
{
    int tx = (int)floorf(wx) >> TSH;
    int ty = (int)floorf(wy) >> TSH;
    if (tx < 0 || ty < 0 || tx >= MAP_N || ty >= MAP_N) return TT_WALL;
    return T.tiles[ty][tx];
}

bool track_is_solid(uint8_t tt) { return tt == TT_WALL; }

void track_surface_phys(uint8_t tt, int offroad_stat, float *spd_mul, float *grip_mul)
{
    const course_spec_t *cs = &COURSES[T.course % COURSE_COUNT];
    float off_bonus = (offroad_stat - 1) * 0.085f; /* Dune Bug (5) gets +0.34 offroad recovery */
    switch (tt) {
    case TT_ROAD:
    case TT_START:
    case TT_BOOST:
        *spd_mul = 1.0f;
        *grip_mul = cs->base_grip / 100.0f;
        break;
    case TT_CURB:
        *spd_mul = 0.98f;
        *grip_mul = (cs->base_grip / 100.0f) * 0.92f;
        break;
    case TT_ICE:
        *spd_mul = 0.98f;
        *grip_mul = 0.34f + off_bonus * 0.35f;
        break;
    case TT_SHORTCUT:
        *spd_mul = clampf(0.56f + off_bonus, 0.56f, 0.95f);
        *grip_mul = 0.55f + off_bonus * 0.5f;
        break;
    case TT_OFFROAD:
    default:
        *spd_mul = clampf(cs->offroad_pen / 100.0f + off_bonus, 0.52f, 0.92f);
        *grip_mul = 0.65f + off_bonus * 0.4f;
        break;
    }
}

int track_nearest_wp(float wx, float wy, int hint)
{
    int best = 0;
    float best_d2 = 1e18f;
    if (hint >= 0 && hint < TRACK_WP) {
        /* Local search window (+/- 8 waypoints) first for speed & continuity */
        for (int o = -8; o <= 8; o++) {
            int k = (hint + o + TRACK_WP) % TRACK_WP;
            float d2 = dist2(wx, wy, T.wp[k].x, T.wp[k].y);
            if (d2 < best_d2) { best_d2 = d2; best = k; }
        }
        if (best_d2 < 140.0f * 140.0f) return best;
    }
    for (int k = 0; k < TRACK_WP; k++) {
        float d2 = dist2(wx, wy, T.wp[k].x, T.wp[k].y);
        if (d2 < best_d2) { best_d2 = d2; best = k; }
    }
    return best;
}

float track_progress(float wx, float wy, int *wp_io)
{
    int w = track_nearest_wp(wx, wy, *wp_io);
    *wp_io = w;
    const wp_t *a = &T.wp[w];
    const wp_t *b = &T.wp[(w + 1) % TRACK_WP];
    float vx = b->x - a->x, vy = b->y - a->y;
    float l2 = vx * vx + vy * vy + 1e-4f;
    float u = clampf(((wx - a->x) * vx + (wy - a->y) * vy) / l2, 0.0f, 0.999f);
    /* Shift origin so start/finish line at wp 3 is 0.0 */
    int rel = (w + TRACK_WP - 3) % TRACK_WP;
    return (float)rel + u;
}

float track_lateral_err(float wx, float wy, int wp)
{
    const wp_t *w = &T.wp[wp % TRACK_WP];
    return (wx - w->x) * w->nx + (wy - w->y) * w->ny;
}

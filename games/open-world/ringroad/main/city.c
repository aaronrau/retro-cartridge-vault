// The city generator (see city.h). Deterministic for a seed: every board builds the same island.
//
// 1. Island: a rounded square (superellipse) with a wobbly coast; always land around the ring.
// 2. River: a meander across the middle, three tiles wide.
// 3. Roads: avenues and streets 11-15 tiles apart, two tiles wide, inside the Ring Road loop.
//    Some inner roads are cut for T-junctions and bigger blocks; only some avenues bridge the river.
// 4. Pavements beside every road; blocks are what is left, filled by district (nearest seed):
//    downtown towers, old-town brick, dock sheds and container yards, suburban houses, a park.
// 5. The coast: beaches, piers on the docks side; the riverbanks: promenades and trees.
// 6. Places: garage, bank, precinct, clinic, three paint shops, six job beacons.
#include "city.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

uint8_t city_t[MAP_N * MAP_N];
uint8_t city_i[MAP_N * MAP_N];
uint16_t city_b[MAP_N * MAP_N];
bld_t city_bld[MAX_BLD];
int city_nbld;
place_t city_place[MAX_PLACES];
int city_nplace;

#define RING_LO 18
#define RING_HI 110          /* last road starts here: tiles 110, 111 */
#define AT(x, y) city_t[(y) * MAP_N + (x)]
#define INF(x, y) city_i[(y) * MAP_N + (x)]

static uint32_t s_rng;
static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static float rf(void) { return (rnd() & 0xFFFFFF) / 16777216.0f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static const struct { uint8_t x, y, d; } SEEDS[] = {
    {62, 38, D_DOWNTOWN}, {78, 52, D_DOWNTOWN}, {26, 32, D_OLDTOWN}, {28, 64, D_OLDTOWN}, {50, 56, D_OLDTOWN},
    {106, 34, D_DOCKS},   {106, 88, D_DOCKS},   {34, 102, D_SUBURBS}, {70, 100, D_SUBURBS}, {46, 86, D_SUBURBS},
};
static const char *const DNAMES[D_COUNT] = {"DOWNTOWN", "OLD TOWN", "THE DOCKS", "THE SUBURBS", "THE PARK"};
static int8_t s_park_x0 = -1, s_park_y0, s_park_x1, s_park_y1;   /* park block, tiles inclusive */

int city_district(int tx, int ty)
{
    if (s_park_x0 >= 0 && tx >= s_park_x0 && tx <= s_park_x1 && ty >= s_park_y0 && ty <= s_park_y1) return D_PARK;
    int best = 0, bd = 1 << 30;
    for (unsigned i = 0; i < sizeof(SEEDS) / sizeof(SEEDS[0]); i++) {
        int d = abs(tx - SEEDS[i].x) + abs(ty - SEEDS[i].y);
        if (d < bd) { bd = d; best = SEEDS[i].d; }
    }
    return best;
}

const char *city_district_name(int d) { return d >= 0 && d < D_COUNT ? DNAMES[d] : "TOWN"; }

/* ------------------------------------------------------------------ shape */

static float s_ph[5];

static bool island(int x, int y)
{
    if (x >= RING_LO - 4 && x <= RING_HI + 5 && y >= RING_LO - 4 && y <= RING_HI + 5) return true;
    float dx = x + 0.5f - 64, dy = y + 0.5f - 64, th = atan2f(dy, dx);
    float R = 55.5f + 1.8f * sinf(3 * th + s_ph[0]) + 1.2f * sinf(7 * th + s_ph[1]) + 0.6f * sinf(13 * th + s_ph[2]);
    float ax = fabsf(dx) / R, ay = fabsf(dy) / R;
    return ax * ax * ax * ax + ay * ay * ay * ay < 1;
}

static float river_y(int x) { return 76 + 2.5f * sinf(x * 0.09f + s_ph[3]) + 1.3f * sinf(x * 0.23f + s_ph[4]); }

/* ------------------------------------------------------------------ roads */

static int s_av[16], s_nav, s_st[16], s_nst;

static void stamp_road(int x, int y, bool vertical, int lane_dir, bool bridge_ok)
{
    int t = AT(x, y);
    if (t == T_WATER) {
        if (!bridge_ok || !island(x, y)) return;
        AT(x, y) = T_BRIDGE;
    } else if (t != T_BRIDGE) {
        AT(x, y) = T_ROAD;
    }
    uint8_t f = INF(x, y);
    f |= vertical ? RI_V : RI_H;
    if ((f & RI_V) && (f & RI_H)) f = (f & ~(RI_LANE | RI_DIR)) | RI_X;
    else f = (f & ~RI_DIR) | RI_LANE | (uint8_t)lane_dir;
    INF(x, y) = f;
}

static void place_positions(int *pos, int *n, bool avoid_river)
{
    int ry0 = 999, ry1 = -999;
    if (avoid_river) {
        for (int x = RING_LO; x <= RING_HI + 1; x++) {
            float c = river_y(x);
            if ((int)floorf(c - 1.6f) < ry0) ry0 = (int)floorf(c - 1.6f);
            if ((int)ceilf(c + 1.6f) > ry1) ry1 = (int)ceilf(c + 1.6f);
        }
    }
    *n = 0;
    pos[(*n)++] = RING_LO;
    while (1) {
        int p = pos[*n - 1] + rr(11, 15);
        if (avoid_river && p + 2 >= ry0 - 1 && p - 1 <= ry1 + 1) p = ry1 + 3;   /* clear the river and its banks */
        if (p > RING_HI - 9) break;
        pos[(*n)++] = p;
    }
    int last = pos[*n - 1], mid = (last + RING_HI) / 2;
    if (RING_HI - last > 17 && !(avoid_river && mid + 2 >= ry0 - 1 && mid - 1 <= ry1 + 1)) pos[(*n)++] = mid;
    pos[(*n)++] = RING_HI;
}

static void lay_roads(void)
{
    place_positions(s_av, &s_nav, false);
    place_positions(s_st, &s_nst, true);

    /* which inner avenues bridge the river: the ring always, then about half, at least two */
    bool bridge[16];
    int nb = 0;
    for (int i = 0; i < s_nav; i++) {
        bridge[i] = i == 0 || i == s_nav - 1 || rf() < 0.45f;
        nb += bridge[i] && i && i < s_nav - 1;
    }
    for (int i = 1; i < s_nav - 1 && nb < 2; i++) {
        if (!bridge[i]) { bridge[i] = true; nb++; }
    }
    /* avenues, each maybe missing one block */
    for (int i = 0; i < s_nav; i++) {
        int cut = (i > 0 && i < s_nav - 1 && !bridge[i] && rf() < 0.6f) ? rr(0, s_nst - 2) : -1;
        for (int y = RING_LO; y <= RING_HI + 1; y++) {
            if (cut >= 0 && y > s_st[cut] + 1 && y < s_st[cut + 1]) continue;
            stamp_road(s_av[i], y, true, DIR_S, bridge[i]);
            stamp_road(s_av[i] + 1, y, true, DIR_N, bridge[i]);
        }
    }
    /* streets */
    for (int j = 0; j < s_nst; j++) {
        int cut = (j > 0 && j < s_nst - 1 && rf() < 0.4f) ? rr(0, s_nav - 2) : -1;
        for (int x = RING_LO; x <= RING_HI + 1; x++) {
            if (cut >= 0 && x > s_av[cut] + 1 && x < s_av[cut + 1]) continue;
            stamp_road(x, s_st[j], false, DIR_W, false);
            stamp_road(x, s_st[j] + 1, false, DIR_E, false);
        }
    }
    /* stop lines before junctions; lanes that run into water are dead ends (no flag needed) */
    for (int y = 0; y < MAP_N; y++)
        for (int x = 0; x < MAP_N; x++) {
            uint8_t f = INF(x, y);
            if (!(f & RI_LANE) || !city_is_road(AT(x, y))) continue;
            int d = f & RI_DIR, nx = x + DIR_DX[d], ny = y + DIR_DY[d];
            if (city_info(nx, ny) & RI_X) INF(x, y) |= RI_STOP;
        }
}

/* ------------------------------------------------------------------ buildings */

static int add_building(int x, int y, int w, int h, int height, int style, int flags)
{
    if (city_nbld >= MAX_BLD || w < 1 || h < 1) return -1;
    int id = city_nbld++;
    city_bld[id] = (bld_t){(uint8_t)x, (uint8_t)y, (uint8_t)w, (uint8_t)h, (uint8_t)height, (uint8_t)style,
                           (uint8_t)flags, (uint8_t)rr(0, 8)};
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) {
            AT(xx, yy) = T_BLDG;
            city_b[yy * MAP_N + xx] = (uint16_t)(id + 1);
        }
    return id;
}

static void scatter_trees(int x0, int y0, int w, int h, float p)
{
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++)
            if (AT(x, y) == T_GRASS && rf() < p) AT(x, y) = T_TREE;
}

static void fill_rect_t(int x0, int y0, int w, int h, int t)
{
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) AT(x, y) = (uint8_t)t;
}

static void place_lot(int x, int y, int w, int h, int d)
{
    switch (d) {
    case D_DOWNTOWN:
        if (rf() < 0.12f) {
            fill_rect_t(x, y, w, h, T_PLAZA);
            if (w >= 3 && h >= 3) AT(x + w / 2, y + h / 2) = T_TREE;
        } else {
            static const uint8_t st[] = {BS_GLASS, BS_CONCRETE, BS_VIOLET, BS_GLASS};
            int hgt = rr(64, 132) + (w * h > 25 ? 12 : 0);
            add_building(x, y, w, h, hgt > 150 ? 150 : hgt, st[rr(0, 3)], rf() < 0.6f ? BF_LIT : 0);
        }
        break;
    case D_OLDTOWN:
        if (rf() < 0.08f) {
            fill_rect_t(x, y, w, h, T_PLAZA);
        } else {
            static const uint8_t st[] = {BS_BRICK, BS_SAND, BS_BRICK, BS_CONCRETE};
            add_building(x, y, w, h, rr(26, 60), st[rr(0, 3)], rf() < 0.5f ? BF_LIT : 0);
        }
        break;
    case D_DOCKS:
        if (rf() < 0.35f) {
            fill_rect_t(x, y, w, h, T_LOT);
            for (int yy = y; yy + 1 < y + h; yy += 3)          /* rows of containers */
                for (int xx = x + 1; xx < x + w - 1; xx++)
                    if (rf() < 0.55f) add_building(xx, yy, 1, 2, rr(9, 12), BS_SHED, BF_CRATE);
        } else {
            add_building(x, y, w, h, rr(22, 36), BS_SHED, 0);
        }
        break;
    case D_SUBURBS: {
        int hw = w > 2 ? w - 1 : w, hh = h > 2 ? h - 1 : h;
        int hx = x + (rf() < 0.5f ? 0 : w - hw), hy = y + (rf() < 0.5f ? 0 : h - hh);
        add_building(hx, hy, hw, hh, rr(14, 20), rf() < 0.75f ? BS_HOUSE : BS_SAND, rf() < 0.5f ? BF_LIT : 0);
        scatter_trees(x, y, w, h, 0.35f);
        break;
    }
    default:
        break;
    }
}

static void lots(int x, int y, int w, int h, int d)
{
    int minl = d == D_DOCKS ? 4 : 3;
    int maxl = d == D_SUBURBS ? 4 : d == D_DOWNTOWN ? 6 : d == D_DOCKS ? 8 : 5;
    bool vert = w >= h;
    if (vert && w > maxl && w >= 2 * minl) {
        int s = clampi(w * rr(35, 65) / 100, minl, w - minl);
        lots(x, y, s, h, d);
        lots(x + s, y, w - s, h, d);
    } else if (h > maxl && h >= 2 * minl) {
        int s = clampi(h * rr(35, 65) / 100, minl, h - minl);
        lots(x, y, w, s, d);
        lots(x, y + s, w, h - s, d);
    } else if (w > maxl && w >= 2 * minl) {
        int s = clampi(w * rr(35, 65) / 100, minl, w - minl);
        lots(x, y, s, h, d);
        lots(x + s, y, w - s, h, d);
    } else {
        place_lot(x, y, w, h, d);
    }
}

static void park(int x0, int y0, int w, int h)
{
    scatter_trees(x0, y0, w, h, 0.22f);
    int cx = x0 + w / 2, cy = y0 + h / 2;
    for (int x = x0; x < x0 + w; x++) AT(x, cy) = T_PLAZA;          /* cross paths */
    for (int y = y0; y < y0 + h; y++) AT(cx, y) = T_PLAZA;
    if (w >= 8 && h >= 7) {                                          /* a pond in one quarter */
        int px = x0 + w / 4, py = y0 + h / 4, rx = w / 4 - 1, ry = h / 4 - 1;
        for (int y = py - ry; y <= py + ry; y++)
            for (int x = px - rx; x <= px + rx; x++) {
                float u = (x - px) / (rx + 0.5f), v = (y - py) / (ry + 0.5f);
                if (u * u + v * v < 1 && AT(x, y) != T_PLAZA) AT(x, y) = T_WATER;
            }
    }
}

/* ------------------------------------------------------------------ regions */

static bool near_type(int x, int y, int t, int r)
{
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (city_tile(x + dx, y + dy) == t) return true;
    return false;
}

static void fill_regions(void)
{
    /* label free land (T_GRASS) by 4-connected flood fill; city_b holds labels for now */
    uint16_t *q = malloc(sizeof(uint16_t) * MAP_N * MAP_N);
    if (!q) return;
    memset(city_b, 0, sizeof(city_b));
    uint16_t label = 0;
    for (int sy = 0; sy < MAP_N; sy++)
        for (int sx = 0; sx < MAP_N; sx++) {
            if (AT(sx, sy) != T_GRASS || city_b[sy * MAP_N + sx]) continue;
            label++;
            int head = 0, tail = 0, x0 = sx, x1 = sx, y0 = sy, y1 = sy, count = 0;
            bool coast = false;
            q[tail++] = (uint16_t)(sy * MAP_N + sx);
            city_b[sy * MAP_N + sx] = label;
            while (head < tail) {
                int p = q[head++], x = p % MAP_N, y = p / MAP_N;
                count++;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
                if (x < RING_LO || x > RING_HI + 1 || y < RING_LO || y > RING_HI + 1) coast = true;
                for (int k = 0; k < 4; k++) {
                    int nx = x + DIR_DX[k], ny = y + DIR_DY[k];
                    if ((unsigned)nx >= MAP_N || (unsigned)ny >= MAP_N) continue;
                    int np = ny * MAP_N + nx;
                    if (AT(nx, ny) == T_GRASS && !city_b[np]) {
                        city_b[np] = label;
                        q[tail++] = (uint16_t)np;
                    }
                }
            }
            /* remember the region in the queue's first slot: process after labelling */
            int w = x1 - x0 + 1, h = y1 - y0 + 1;
            if (coast) continue;                         /* the coast band: done below, per tile */
            bool rect = count == w * h;
            int d = city_district(x0 + w / 2, y0 + h / 2);
            for (int y = y0; y <= y1; y++)               /* mark as handled */
                for (int x = x0; x <= x1; x++)
                    if (city_b[y * MAP_N + x] == label) city_b[y * MAP_N + x] = 0xFFFF;
            if (rect && d == D_PARK) {
                park(x0, y0, w, h);
            } else if (rect) {
                lots(x0, y0, w, h, d);
            } else {
                /* riverbanks and odd shapes: promenade by the water, trees */
                for (int y = y0; y <= y1; y++)
                    for (int x = x0; x <= x1; x++) {
                        if (AT(x, y) != T_GRASS) continue;
                        if (near_type(x, y, T_WATER, 1)) AT(x, y) = T_PLAZA;
                        else if (rf() < 0.25f) AT(x, y) = T_TREE;
                    }
            }
        }
    free(q);
    /* city_b: clear the labels (buildings set theirs as they were added, but labels overlap them) */
    for (int i = 0; i < MAP_N * MAP_N; i++) {
        if (AT(i % MAP_N, i / MAP_N) != T_BLDG) city_b[i] = 0;
    }

    /* the coast band, per tile */
    for (int y = 0; y < MAP_N; y++)
        for (int x = 0; x < MAP_N; x++) {
            if (AT(x, y) != T_GRASS) continue;
            int d = city_district(x, y);
            bool sea = near_type(x, y, T_WATER, 1);
            if (d == D_DOCKS) {
                AT(x, y) = sea ? T_DOCK : T_LOT;
            } else if (sea || (near_type(x, y, T_WATER, 2) && y > 64)) {
                AT(x, y) = T_SAND;
            } else if (rf() < 0.2f) {
                AT(x, y) = T_TREE;
            }
        }
    /* containers on the dock yards outside the ring */
    for (int y = 1; y < MAP_N - 2; y += 3)
        for (int x = 1; x < MAP_N - 1; x++)
            if (AT(x, y) == T_LOT && AT(x, y + 1) == T_LOT && (x < RING_LO - 1 || x > RING_HI + 2) && rf() < 0.35f &&
                !near_type(x, y, T_WALK, 1) && !near_type(x, y + 1, T_WALK, 1))
                add_building(x, y, 1, 2, rr(9, 12), BS_SHED, BF_CRATE);
    /* piers on the docks side */
    for (int y = RING_LO; y <= RING_HI; y += 7) {
        for (int x = MAP_N / 2; x < MAP_N; x++) {
            if (AT(x, y) != T_DOCK || city_district(x, y) != D_DOCKS) continue;
            if (AT(x + 1, y) != T_WATER) continue;
            for (int k = 1; k <= 5 && x + k < MAP_N; k++) {
                if (AT(x + k, y) != T_WATER) break;
                AT(x + k, y) = T_DOCK;
                if (AT(x + k, y + 1) == T_WATER) AT(x + k, y + 1) = T_DOCK;
            }
            break;
        }
    }
}

/* ------------------------------------------------------------------ places */

/* A building's "front": a pavement tile beside it that touches a lane. */
static bool front_of(int b, int *ox, int *oy)
{
    const bld_t *B = &city_bld[b];
    for (int k = 0; k < 2 * (B->w + B->h); k++) {
        int i = (k * 7 + 3) % (2 * (B->w + B->h)), x, y;
        if (i < B->w) { x = B->x + i; y = B->y - 1; }
        else if (i < 2 * B->w) { x = B->x + i - B->w; y = B->y + B->h; }
        else if (i < 2 * B->w + B->h) { x = B->x - 1; y = B->y + i - 2 * B->w; }
        else { x = B->x + B->w; y = B->y + i - 2 * B->w - B->h; }
        if (city_tile(x, y) != T_WALK) continue;
        for (int d = 0; d < 4; d++)
            if (city_info(x + DIR_DX[d], y + DIR_DY[d]) & RI_LANE) { *ox = x; *oy = y; return true; }
    }
    return false;
}

static int add_place(int kind, int x, int y, int tier)
{
    if (city_nplace >= MAX_PLACES) return -1;
    int i = city_nplace++;
    city_place[i] = (place_t){(uint8_t)kind, (uint8_t)x, (uint8_t)y, (uint8_t)city_district(x, y), (uint8_t)tier};
    if (kind != PL_BEACON) {
        AT(x, y) = T_PAD;
        INF(x, y) = (uint8_t)(i + 1);
    }
    return i;
}

static bool far_from_places(int x, int y, int min)
{
    for (int i = 0; i < city_nplace; i++)
        if (abs(city_place[i].tx - x) + abs(city_place[i].ty - y) < min) return false;
    return true;
}

static void claim_building(int kind, int district, int flags, int style, int height)
{
    for (int tries = 0; tries < 4000; tries++) {
        int b = rr(0, city_nbld - 1);
        bld_t *B = &city_bld[b];
        if (B->flags & ~BF_LIT) continue;
        if (B->w < 2 || B->h < 2) continue;
        if (city_district(B->x + B->w / 2, B->y + B->h / 2) != district && tries < 3000) continue;
        int x, y;
        if (!front_of(b, &x, &y) || !far_from_places(x, y, 14)) continue;
        B->flags = (uint8_t)(flags | BF_LIT);
        if (style >= 0) B->style = (uint8_t)style;
        if (height > 0) B->height = (uint8_t)height;
        add_place(kind, x, y, 0);
        return;
    }
}

static void place_places(void)
{
    city_nplace = 0;
    claim_building(PL_GARAGE, D_OLDTOWN, BF_GARAGE, BS_CONCRETE, 26);
    claim_building(PL_BANK, D_DOWNTOWN, BF_BANK, BS_GOLD, 0);
    claim_building(PL_PRECINCT, D_DOWNTOWN, BF_PRECINCT, BS_CONCRETE, 40);
    claim_building(PL_CLINIC, D_SUBURBS, BF_CLINIC, BS_CONCRETE, 30);
    claim_building(PL_PAINT, D_DOCKS, BF_PAINT, BS_SHED, 20);
    claim_building(PL_PAINT, D_OLDTOWN, BF_PAINT, BS_SHED, 20);
    claim_building(PL_PAINT, D_SUBURBS, BF_PAINT, BS_SHED, 20);
    /* beacons: pavement by a lane, spread out; two of each tier, harder ones further from the garage */
    static const uint8_t want[6] = {D_OLDTOWN, D_DOWNTOWN, D_SUBURBS, D_DOCKS, D_DOWNTOWN, D_SUBURBS};
    static const uint8_t tier[6] = {0, 0, 1, 1, 2, 2};
    for (int k = 0; k < 6; k++) {
        for (int tries = 0; tries < 6000; tries++) {
            int x = rr(RING_LO, RING_HI + 1), y = rr(RING_LO, RING_HI + 1);
            if (AT(x, y) != T_WALK) continue;
            if (city_district(x, y) != want[k] && tries < 4000) continue;
            bool lane = false;
            for (int d = 0; d < 4; d++) lane |= (city_info(x + DIR_DX[d], y + DIR_DY[d]) & RI_LANE) != 0;
            if (!lane || !far_from_places(x, y, 22)) continue;
            add_place(PL_BEACON, x, y, tier[k]);
            break;
        }
    }
}

/* ------------------------------------------------------------------ public */

void city_generate(uint32_t seed)
{
    s_rng = seed ? seed : 0x52494E47u;
    for (int i = 0; i < 5; i++) s_ph[i] = rf() * 6.2831853f;
    memset(city_t, T_WATER, sizeof(city_t));
    memset(city_i, 0, sizeof(city_i));
    memset(city_b, 0, sizeof(city_b));
    city_nbld = 0;
    s_park_x0 = -1;

    for (int y = 0; y < MAP_N; y++)
        for (int x = 0; x < MAP_N; x++)
            if (island(x, y)) AT(x, y) = T_GRASS;
    for (int x = 0; x < MAP_N; x++) {
        float c = river_y(x);
        for (int y = (int)c - 3; y <= (int)c + 3; y++)
            if (y >= 0 && y < MAP_N && fabsf(y + 0.5f - c) < 1.6f && x > 2 && x < MAP_N - 3) AT(x, y) = T_WATER;
    }
    lay_roads();
    /* pavements: free land touching a road */
    for (int y = 1; y < MAP_N - 1; y++)
        for (int x = 1; x < MAP_N - 1; x++) {
            if (AT(x, y) != T_GRASS) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (AT(x + dx, y + dy) == T_ROAD) AT(x, y) = T_WALK;
        }
    /* the park: the block nearest the island's middle, north of the river */
    int best = 1 << 30;
    for (int i = 0; i + 1 < s_nav; i++)
        for (int j = 0; j + 1 < s_nst; j++) {
            int x0 = s_av[i] + 3, x1 = s_av[i + 1] - 2, y0 = s_st[j] + 3, y1 = s_st[j + 1] - 2;
            int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, d = abs(cx - 60) + abs(cy - 60);
            if (x1 - x0 >= 6 && y1 - y0 >= 6 && cy < 70 && d < best) {
                best = d;
                s_park_x0 = (int8_t)x0, s_park_y0 = (int8_t)y0, s_park_x1 = (int8_t)x1, s_park_y1 = (int8_t)y1;
            }
        }
    fill_regions();
    place_places();
}

int city_place_of(int kind, int n)
{
    for (int i = 0; i < city_nplace; i++)
        if (city_place[i].kind == kind && n-- == 0) return i;
    return -1;
}

int city_nearest_place(int kind, float wx, float wy)
{
    int best = -1;
    float bd = 1e30f;
    for (int i = 0; i < city_nplace; i++) {
        if (city_place[i].kind != kind) continue;
        float dx = city_place[i].tx * TS + TS / 2 - wx, dy = city_place[i].ty * TS + TS / 2 - wy, d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static bool random_tile(int tx, int ty, int dmin, int dmax, uint32_t (*rnd_)(void), int *ox, int *oy, bool lane)
{
    for (int k = 0; k < 96; k++) {
        int x = tx + (int)(rnd_() % (uint32_t)(2 * dmax + 1)) - dmax, y = ty + (int)(rnd_() % (uint32_t)(2 * dmax + 1)) - dmax;
        int d2 = (x - tx) * (x - tx) + (y - ty) * (y - ty);
        if (d2 < dmin * dmin || d2 > dmax * dmax) continue;
        if (lane ? !(city_info(x, y) & RI_LANE) || !city_is_road(city_tile(x, y)) : city_tile(x, y) != T_WALK) continue;
        *ox = x, *oy = y;
        return true;
    }
    return false;
}

bool city_random_lane(int tx, int ty, int dmin, int dmax, uint32_t (*rnd_)(void), int *ox, int *oy)
{
    return random_tile(tx, ty, dmin, dmax, rnd_, ox, oy, true);
}

bool city_random_walk(int tx, int ty, int dmin, int dmax, uint32_t (*rnd_)(void), int *ox, int *oy)
{
    return random_tile(tx, ty, dmin, dmax, rnd_, ox, oy, false);
}

bool city_los(float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    int n = (int)(len / 6) + 1;
    for (int i = 1; i < n; i++) {
        float t = (float)i / n;
        if (city_tile((int)(ax + dx * t) >> TSH, (int)(ay + dy * t) >> TSH) == T_BLDG) return false;
    }
    return true;
}

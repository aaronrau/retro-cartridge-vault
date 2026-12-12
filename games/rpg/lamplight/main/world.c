// Lamplight's world: the overworld of the Vale (drawn by hand as text below), the regions that
// each wall of Dusk closes off, and the generator for dungeon floors.
#include <stdio.h>
#include "game_int.h"

/* ~ sea  . grass  " flowers  T forest  n hills  ^ mountains  : sand  = road  # bridge  % swamp  x ash
 * 1 2 3 walls of Dusk (lamp 1, 2, 3 burns each away)
 * A Hearth  B Brinewick  C Emberford  a Moss Grotto  b Tide Caves  c Cinder Peak  d Hollow Spire */
static const char *const MAP[OW_H] = {
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~^~~~~~:~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~^^~^^^^^~^^~^~~:~~~~~~~~:::^^^^~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~:~~^^^^^^^^^^^^^^^^^^::~:~~::::.^^^^^^~~~~~~~",
    "~~~~~~~~~~~~~~~~~:~~^^^^^^^^.....^^^^^^^\"::::::.\".^^^^^^^^~~~~~~",
    "~~~~~~~~~~~~~~~~::~:^^^^...........\".^^^^........^^^^^^^^^^^~~~~",
    "~~~~~~~~~~~~~~^~~^^^^^^...\"..........^^^^.........^^^^^c^^^^~~~~",
    "~~~~~~~~~~~~^~^^^^^^^^^..\"............^^^......x..^^^^^=^^^^^~~~",
    "~~~~~~~~~~~::~^^^^^^^^^.\"...\".........^^^...xx.xxxxx.^==^^^^~~~~",
    "~~~~~~~~~:~::::...^^^^^...:::::::::...^^^\"x.xxxxxxxxx==.x..:~~~~",
    "~~~~~~~~~:~:....\".......:::~~~~~~~:::.^^^xx.xxxxxxxx==xxx..::~~~",
    "~~~~~~~~~:::..\"\"...\"...::~~~~~~~~~~~::^^^.xxxxxxxxx==xxxx:::~~~~",
    "~~~~~~~~::............::~~~~~~~~~~~~~:^^^xxxxxxxxx==xxxxx:~~~~~~",
    "~~~~~~:::TTTT.\"....\".::~~~~~~~~~~~~~~~:^xxxxxxxx===xxxxxx:~~~~~~",
    "~~~~~~:TaTTT.........:~~~~~~~~~~~~~~~~~^x.xxxxxC=xxxxxxxx::~~~~~",
    "~~~~~~:TTTTTTT.......:~~~~~~~:::~~~~~~~^.xxxx===xxxxxxxxxx:~~~~~",
    "~~~~~~:TTTTTTT..\"\"...:~~~~~~::d::~~~~~~^xxx=====xxxxxxxxx.::~~~~",
    "~~~~:::T=TTT.T.......:~~~~~~::.::######3====Tx=xxxxxxxxxxnn:~~~~",
    "~~~~:TTT=TTTT%.......:~~~~~~~:::~~~~~~~^.xTTT==xxxxxxxxxnnn:~:~~",
    "~~~~:TTT=TT%%%%%%....::~~~~~~~~~~~~~~~:^.TTT==Txxxxxxxxx.nn::~~~",
    "~~~~:...=.%%%%%%......:~~~~~~~~~~~~~~::^..TT=TTxxxx.xx...nn:~~~~",
    "~~::::..==\"%%%%.......:::~~~~~~~~~~~::.^....=.xx..x......nn:::~~",
    "~~~~~:...=.\"..%\"........:::~~~~~~::::..^....=..............n:~~~",
    "~~~:::...=................:~~:::::.....^....=......\"..\".....:~:~",
    "~~~:~:...=.\"............\":^~~^^^^......^^^^^=^^^^^..........:~~~",
    "~~~~~:n..==..\"........\".\":~~~^^^^^^^^^^^^^^^=^^^^^^^^^^^^^^^^~~~",
    "~~~:::....=..............:~~^^^^^^^^^^^^^^^^2^^^^^^^^^^^^^^^^~~~",
    "~~~:~:..\".=....TTTT......:~~:..^^^^^^^^^^...=...^^^^^^^^^^^^^~~~",
    "~~~~:::...==.\"TTTTT.....\":~~:...\"\"..........=....\"........:::~~~",
    "~~~~:~:....=.TTTTTTT...\"::~~:....TT.....\"...=......TT.....:~:~~~",
    "~~~~~~:....=..TTTTT.....:~~~:..TTTTTTT\".....=.....TTTTT...:~:~~~",
    "~~~~~:::.\".=...TT.......:~~::..TTTTTTT......=.\"\".TTTTTT...:~~~~~",
    "~~~~~~~:...==\".........::~~:...TTTTTTT..\"...=....TTTTTTT:::~~~~~",
    "~~~~~~~::...=.......\"..:~~~:...TTTTTTT\".....==n..TTTTTTT:~:~~~~~",
    "~~~~~~~~:...=..........:~~::....TTTT.T.....nn=nnnnTTTTT.:~:~~~~~",
    "~~~~~~~~:::.A..........:~~:.....T....\"\"....=============:::~~~~~",
    "~~~~~~~~~~:\"=..........:~~:......\"......====nnnn.......==b::~~~~",
    "~~~~~~~~~~::============#1#=====..\"======......n.....::::::~~~~~",
    "~~~~~~~~~~~::::\"nnnnn..:~~~:...=====..\"...........::::~~:~~~~~~~",
    "~~~~~~~~~~~:~~::::nnnn.::~~:.......=====........:::~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~::~:nnn\"..:~~:.........\".==....\".::~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~::::...:~~:......\".....B.\"..:::~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~:::::~~:.\"\"........:::::::~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~::~~::::..:::::::~~::~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~::~::::~~::~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~:~~~:~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
};

place_t PLACES[PL_COUNT] = {
    {"HEARTH", 0, 0}, {"BRINEWICK", 0, 0}, {"EMBERFORD", 0, 0}, {"MOSS GROTTO", 0, 0},
    {"TIDE CAVES", 0, 0}, {"CINDER PEAK", 0, 0}, {"HOLLOW SPIRE", 0, 0},
};

uint8_t ow_tile[OW_H][OW_W];
uint8_t ow_region[OW_H][OW_W];
uint8_t dg[DG_N][DG_N];
pt_t dg_up, dg_down, dg_chest[2], dg_altar, dg_spring;
static uint8_t s_under[3];   /* what each wall of Dusk stands on */

static int char_tile(char c)
{
    switch (c) {
    case '.': return T_GRASS;
    case '"': return T_FLOWERS;
    case 'T': return T_FOREST;
    case 'n': return T_HILLS;
    case '^': return T_MOUNT;
    case ':': return T_SAND;
    case '=': return T_ROAD;
    case '#': return T_BRIDGE;
    case '%': return T_SWAMP;
    case 'x': return T_ASH;
    case '1': return T_DUSK1;
    case '2': return T_DUSK2;
    case '3': return T_DUSK3;
    case 'A': case 'B': case 'C': return T_TOWN;
    case 'a': case 'b': return T_CAVE;
    case 'c': return T_PEAK;
    case 'd': return T_SPIRE;
    default: return T_SEA;
    }
}

static bool ow_open(int t) { return t != T_SEA && t != T_MOUNT && t != T_DUSK1 && t != T_DUSK2 && t != T_DUSK3; }

/* flood fill one region from (x, y) through open tiles not yet claimed */
static int fill(int x0, int y0, uint8_t r)
{
    static uint16_t q[OW_W * OW_H];
    int h = 0, t = 0, n = 0;
    q[t++] = (uint16_t)(y0 * OW_W + x0);
    ow_region[y0][x0] = r;
    while (h < t) {
        int i = q[h++], x = i % OW_W, y = i / OW_W;
        n++;
        static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; k++) {
            int nx = x + D[k][0], ny = y + D[k][1];
            if (nx < 0 || ny < 0 || nx >= OW_W || ny >= OW_H || ow_region[ny][nx] != 0xFF) continue;
            if (!ow_open(ow_tile[ny][nx])) continue;
            ow_region[ny][nx] = r;
            q[t++] = (uint16_t)(ny * OW_W + nx);
        }
    }
    return n;
}

void world_init(void)
{
    static const char LETTERS[PL_COUNT] = {'A', 'B', 'C', 'a', 'b', 'c', 'd'};
    pt_t wall[3] = {{0, 0}, {0, 0}, {0, 0}};
    for (int y = 0; y < OW_H; y++)
        for (int x = 0; x < OW_W; x++) {
            char c = MAP[y][x];
            ow_tile[y][x] = (uint8_t)char_tile(c);
            for (int p = 0; p < PL_COUNT; p++)
                if (c == LETTERS[p]) PLACES[p].x = (int8_t)x, PLACES[p].y = (int8_t)y;
            if (c >= '1' && c <= '3') wall[c - '1'] = (pt_t){(int8_t)x, (int8_t)y};
        }
    /* a wall stands on a bridge if there is bridge either side, else on road */
    for (int k = 0; k < 3; k++) {
        int x = wall[k].x, y = wall[k].y;
        bool br = (x > 0 && ow_tile[y][x - 1] == T_BRIDGE) || (x < OW_W - 1 && ow_tile[y][x + 1] == T_BRIDGE) ||
                  (y > 0 && ow_tile[y - 1][x] == T_BRIDGE) || (y < OW_H - 1 && ow_tile[y + 1][x] == T_BRIDGE);
        s_under[k] = br ? T_BRIDGE : T_ROAD;
    }
    memset(ow_region, 0xFF, sizeof(ow_region));
    int n0 = fill(PLACES[PL_HEARTH].x, PLACES[PL_HEARTH].y, 0);
    int nr[3];
    for (int k = 0; k < 3; k++) {
        int x = wall[k].x, y = wall[k].y;
        ow_tile[y][x] = s_under[k];   /* open for the fill, closed again below */
        nr[k] = fill(x, y, (uint8_t)(k + 1));
        ow_tile[y][x] = (uint8_t)(T_DUSK1 + k);
    }
    for (int y = 0; y < OW_H; y++)
        for (int x = 0; x < OW_W; x++)
            if (ow_region[y][x] == 0xFF) ow_region[y][x] = 0;
    plat_log("vale: regions %d %d %d %d tiles", n0, nr[0], nr[1], nr[2]);
}

int map_tile(int map, int x, int y)
{
    if (map == 0) {
        if (x < 0 || y < 0 || x >= OW_W || y >= OW_H) return T_SEA;
        int t = ow_tile[y][x];
        if (t >= T_DUSK1 && t <= T_DUSK3 && (W.lamps >> (t - T_DUSK1) & 1)) return s_under[t - T_DUSK1];
        return t;
    }
    if (x < 0 || y < 0 || x >= DG_N || y >= DG_N) return T_WALL;
    return dg[y][x];
}

bool tile_walkable(int t)
{
    switch (t) {
    case T_SEA: case T_MOUNT: case T_DUSK1: case T_DUSK2: case T_DUSK3:
    case T_WALL: case T_CHEST: case T_CHEST_OPEN: case T_ALTAR: case T_ALTAR_LIT: case T_SPRING:
        return false;
    default:
        return true;
    }
}

int tile_danger(int t)
{
    switch (t) {
    case T_ROAD: case T_BRIDGE: return 2;
    case T_GRASS: case T_FLOWERS: case T_SAND: case T_ASH: return 4;
    case T_FOREST: case T_HILLS: return 6;
    case T_SWAMP: return 7;
    case T_FLOOR: return 5;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ dungeon floors */

static uint32_t s_seed;
static int grand(int n)
{
    s_seed ^= s_seed << 13;
    s_seed ^= s_seed >> 17;
    s_seed ^= s_seed << 5;
    return n > 0 ? (int)(s_seed % (uint32_t)n) : 0;
}

typedef struct { int x, y, w, h; } room_t;

static void carve(int x, int y)
{
    if (x > 0 && y > 0 && x < DG_N - 1 && y < DG_N - 1) dg[y][x] = T_FLOOR;
}

static void corridor(int x0, int y0, int x1, int y1)
{
    bool hfirst = grand(2);
    int x = x0, y = y0;
    if (hfirst) {
        while (x != x1) { carve(x, y); x += x1 > x ? 1 : -1; }
        while (y != y1) { carve(x, y); y += y1 > y ? 1 : -1; }
    } else {
        while (y != y1) { carve(x, y); y += y1 > y ? 1 : -1; }
        while (x != x1) { carve(x, y); x += x1 > x ? 1 : -1; }
    }
    carve(x, y);
}

/* a tile inside the room, off its edge (so nothing put there can block a way through) */
static pt_t inner(const room_t *r)
{
    return (pt_t){(int8_t)(r->x + 1 + grand(r->w - 2)), (int8_t)(r->y + 1 + grand(r->h - 2))};
}

void dungeon_build(int d, int f)
{
    memset(dg, T_WALL, sizeof(dg));
    s_seed = 0x9E3779B9u ^ (uint32_t)(d * 7919 + f * 131 + 17);
    for (int i = 0; i < 8; i++) grand(2);
    room_t r[10];
    int n = 0;
    int want = 6 + grand(3) + (d >= 2);
    for (int tries = 0; tries < 600 && n < want; tries++) {
        int w = 4 + grand(4), h = 4 + grand(4);
        int x = 1 + grand(DG_N - w - 2), y = 1 + grand(DG_N - h - 2);
        bool ok = true;
        for (int i = 0; i < n && ok; i++)
            if (x < r[i].x + r[i].w + 2 && r[i].x < x + w + 2 && y < r[i].y + r[i].h + 2 && r[i].y < y + h + 2)
                ok = false;
        if (ok) r[n++] = (room_t){x, y, w, h};
    }
    for (int i = 0; i < n; i++)
        for (int y = r[i].y; y < r[i].y + r[i].h; y++)
            for (int x = r[i].x; x < r[i].x + r[i].w; x++) dg[y][x] = T_FLOOR;
    /* join each room to the nearest one before it, then one loop */
    for (int i = 1; i < n; i++) {
        int best = 0, bd = 1 << 30;
        int cx = r[i].x + r[i].w / 2, cy = r[i].y + r[i].h / 2;
        for (int j = 0; j < i; j++) {
            int dx = r[j].x + r[j].w / 2 - cx, dy = r[j].y + r[j].h / 2 - cy, dd = dx * dx + dy * dy;
            if (dd < bd) bd = dd, best = j;
        }
        corridor(cx, cy, r[best].x + r[best].w / 2, r[best].y + r[best].h / 2);
    }
    if (n > 3) {
        int a = 1 + grand(n - 1), b = 1 + grand(n - 1);
        if (a != b) corridor(r[a].x + r[a].w / 2, r[a].y + r[a].h / 2, r[b].x + r[b].w / 2, r[b].y + r[b].h / 2);
    }
    /* distances from the way in decide where the way on is: the farthest room */
    dg_up = inner(&r[0]);
    static int16_t dist[DG_N][DG_N];
    static uint16_t q[DG_N * DG_N];
    for (int y = 0; y < DG_N; y++)
        for (int x = 0; x < DG_N; x++) dist[y][x] = -1;
    int h = 0, t = 0;
    q[t++] = (uint16_t)(dg_up.y * DG_N + dg_up.x);
    dist[dg_up.y][dg_up.x] = 0;
    while (h < t) {
        int i = q[h++], x = i % DG_N, y = i / DG_N;
        static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; k++) {
            int nx = x + D[k][0], ny = y + D[k][1];
            if (dg[ny][nx] != T_FLOOR || dist[ny][nx] >= 0) continue;
            dist[ny][nx] = (int16_t)(dist[y][x] + 1);
            q[t++] = (uint16_t)(ny * DG_N + nx);
        }
    }
    int order[10];
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = 1; i < n; i++)   /* rooms, farthest first */
        for (int j = i; j > 0; j--) {
            int a = order[j], b = order[j - 1];
            int da = dist[r[a].y + r[a].h / 2][r[a].x + r[a].w / 2], db = dist[r[b].y + r[b].h / 2][r[b].x + r[b].w / 2];
            if (da > db) order[j] = b, order[j - 1] = a;
        }
    int far = order[0] == 0 ? order[1] : order[0];
    bool last = f == DUNGEON_FLOORS[d] - 1;
    pt_t goal = inner(&r[far]);
    dg_up.x = dg_up.x;   /* (kept) */
    if (last) dg_altar = goal, dg_down = (pt_t){-1, -1};
    else dg_down = goal, dg_altar = (pt_t){-1, -1};
    int k = 0;
    for (int i = 1; i < n && k < 2; i++) {
        int ri = order[i];
        if (ri == 0 || ri == far) continue;
        dg_chest[k++] = inner(&r[ri]);
    }
    while (k < 2) {   /* too few rooms: share one */
        pt_t p;
        do p = inner(&r[far]);
        while ((p.x == goal.x && p.y == goal.y) || (k == 1 && p.x == dg_chest[0].x && p.y == dg_chest[0].y));
        dg_chest[k++] = p;
    }
    dg[dg_up.y][dg_up.x] = T_UP;
    dg_spring = (pt_t){-1, -1};
    if (last) {   /* a spring in the room you arrive in, before the keeper */
        do dg_spring = inner(&r[0]);
        while (dg_spring.x == dg_up.x && dg_spring.y == dg_up.y);
        dg[dg_spring.y][dg_spring.x] = T_SPRING;
    }
    if (last) dg[dg_altar.y][dg_altar.x] = (W.lamps >> d & 1) || (d == 3 && W.won) ? T_ALTAR_LIT : T_ALTAR;
    else dg[dg_down.y][dg_down.x] = T_DOWN;
    for (int c = 0; c < 2; c++)
        dg[dg_chest[c].y][dg_chest[c].x] = (W.chests[d] >> (f * 2 + c) & 1) ? T_CHEST_OPEN : T_CHEST;
}

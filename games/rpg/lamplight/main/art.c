// Lamplight's pictures, drawn as text: one character per pixel, built into 8-bit images at start.
// All of it is original. Letters are fixed colours (the table below); the digits 1-9 take the
// colours of a "variant", which is how the dungeons are recoloured and monsters come in palette
// swaps of the same drawing. Monsters are drawn as their left half and mirrored, with the right
// half one shade darker (light from the upper left).
#include "game_int.h"

/* ------------------------------------------------------------------ colours */

static uint8_t KEY[128];

static void keys_init(void)
{
    static const struct { char k; uint8_t c; } K[] = {
        {'k', P_INK},     {'w', P_WHITE},   {'L', P_LGREY},    {'g', P_GREY},     {'d', P_DGREY},
        {'x', P_SHADOW},  {'r', P_RED},     {'R', P_RED_HI},   {'q', P_RED_DK},   {'o', P_FIRE},
        {'O', P_FIRE_HI}, {'u', P_FIRE_DK}, {'y', P_GOLD},     {'Y', P_GOLD_HI},  {'z', P_GOLD_DK},
        {'b', P_BONE},    {'B', P_BONE_DK}, {'s', P_SKIN},     {'F', P_SKIN_HI},  {'S', P_SKIN_DK},
        {'h', P_HAIR_BR}, {'H', P_HAIR_BK}, {'X', P_HAIR_BL},  {'Z', P_HAIR_RD},  {'n', P_WOOD},
        {'W', P_WOOD_HI}, {'N', P_WOOD_DK}, {'e', P_LEAF},     {'G', P_LEAF_HI},  {'E', P_LEAF_DK},
        {'v', P_BLUE},    {'V', P_BLUE_HI}, {'c', P_BLUE_DK},  {'m', P_PURP},     {'M', P_PURP_HI},
        {'j', P_PURP_DK}, {'a', P_WATER},   {'A', P_WATER_HI}, {'D', P_WATER_DK}, {'Q', P_DEEP},
        {'p', P_PINK},    {'P', P_PINK_DK}, {'i', P_ICE},      {'I', P_ICE_HI},   {'t', P_TEAL},
        {'T', P_TEAL_HI}, {'f', P_FOG},     {'l', P_FOG_HI},   {'J', P_FOG_DK},   {'U', P_LAVA_HI},
        {'K', P_LAVA},
    };
    for (unsigned i = 0; i < sizeof(K) / sizeof(K[0]); i++) KEY[(int)K[i].k] = K[i].c;
}

typedef struct { uint8_t c[10]; } vpal_t;   /* c[1..9] for the digits */

static void build(const char *const *rows, int w, int h, const vpal_t *v, uint8_t *dst)
{
    for (int y = 0; y < h; y++) {
        const char *r = rows[y];
        int n = (int)strlen(r);
        if (n != w) plat_log("art: row %d is %d wide, not %d: \"%s\"", y, n, w, r);
        for (int x = 0; x < w; x++) {
            char ch = x < n ? r[x] : '.';
            uint8_t c = 0;
            if (ch >= '1' && ch <= '9') c = v ? v->c[ch - '0'] : 0;
            else if (ch != '.' && ch != ' ') {
                c = KEY[(unsigned char)ch & 127];
                if (!c) plat_log("art: unknown key '%c'", ch);
            }
            dst[y * w + x] = c;
        }
    }
}

/* a half drawing (w/2 wide) mirrored into a whole one; the right half a shade darker */
static void build_mirror(const char *const *rows, int w, int h, const vpal_t *v, uint8_t *dst)
{
    static const char SHADE[128] = {['1'] = '2', ['2'] = '3', ['4'] = '5', ['5'] = '6', ['w'] = 'L'};
    char line[40];
    const char *one[1] = {line};
    for (int y = 0; y < h; y++) {
        const char *r = rows[y];
        int hw = w / 2, n = (int)strlen(r);
        if (n != hw) plat_log("art: half row %d is %d wide, not %d: \"%s\"", y, n, hw, r);
        for (int x = 0; x < hw; x++) {
            char ch = x < n ? r[x] : '.';
            line[x] = ch;
            char s = SHADE[(unsigned char)ch & 127];
            line[w - 1 - x] = s ? s : ch;
        }
        line[w] = 0;
        build(one, w, 1, v, dst + y * w);
    }
}

/* ------------------------------------------------------------------ the land */

/* small hash noise for the procedural ground */
static uint32_t hash2(int x, int y, int s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

uint8_t art_tile[T_COUNT][2][TS * TS];
uint8_t art_obj[T_COUNT][2][TS * TS];
uint8_t art_walk[3][3][16 * 16];
uint8_t art_party_walk[NHERO][3][3][16 * 16];
uint8_t art_hero[NHERO][2][16 * 16];

static void ground(uint8_t *d, int kind, int frame)
{
    for (int y = 0; y < TS; y++)
        for (int x = 0; x < TS; x++) {
            uint32_t h = hash2(x, y, kind * 7 + 1);
            uint8_t c;
            switch (kind) {
            case T_GRASS:
            case T_FLOWERS:
                c = P_GRASS;
                if ((h & 31) == 0) c = P_GRASS_HI;
                /* tufts: a little "v" of dark grass */
                if (((x == 3 || x == 5) && y == 4) || (x == 4 && y == 5)) c = P_GRASS_DK;
                if (((x == 10 || x == 12) && y == 11) || (x == 11 && y == 12)) c = P_GRASS_DK;
                if (x == 12 && y == 2) c = P_GRASS_HI;
                if (x == 2 && y == 13) c = P_GRASS_HI;
                if (kind == T_FLOWERS) {
                    static const int8_t FL[4][3] = {{4, 9, P_PINK}, {11, 4, P_WHITE}, {8, 13, P_GOLD}, {13, 8, P_PINK}};
                    for (int i = 0; i < 4; i++) {
                        int fx = FL[i][0], fy = FL[i][1];
                        if ((x == fx && (y == fy - 1 || y == fy + 1)) || (y == fy && (x == fx - 1 || x == fx + 1)))
                            c = (uint8_t)FL[i][2];
                        if (x == fx && y == fy) c = P_GOLD_HI;
                    }
                }
                break;
            case T_SAND:
                c = P_SAND;
                if ((h & 15) == 0) c = P_SAND_DK;
                else if ((h & 15) == 1) c = P_SAND_HI;
                break;
            case T_ROAD:
                c = P_DIRT;
                if ((h & 15) == 0) c = P_DIRT_DK;
                else if ((h & 31) == 1) c = P_DIRT_HI;
                break;
            case T_SWAMP:
                c = (h & 7) == 0 ? P_MOSS : P_GRASS_DK;
                {
                    int dx = x - 5, dy = y - 6, ex = x - 11, ey = y - 12;
                    if (dx * dx + dy * dy * 2 < 12 || ex * ex + ey * ey * 2 < 8) c = P_WATER_DK;
                    if ((x == 4 && y == 5) || (x == 10 && y == 11)) c = P_WATER;
                }
                break;
            case T_ASH:
                c = (h & 3) == 0 ? P_STONE_DK : P_DGREY;
                if ((h & 127) == 5) c = frame ? P_FIRE_HI : P_FIRE;
                if ((h & 63) == 9) c = P_STONE;
                break;
            case T_SEA: {
                c = P_WATER;
                /* short wave crests that drift right on the second frame */
                int wx = (x + frame * 3) & 15;
                if ((y == 3 && wx >= 2 && wx <= 5) || (y == 10 && wx >= 9 && wx <= 12)) c = P_WATER_HI;
                if ((y == 4 && wx >= 3 && wx <= 6) || (y == 11 && wx >= 10 && wx <= 13)) c = P_WATER_DK;
                break;
            }
            case T_DUSK1: {
                /* the Dusk: swirling fog */
                float a = (float)x * 0.7f + (float)y * 0.4f + frame * 1.6f;
                float b = sinf(a) + sinf((float)y * 0.9f - (float)x * 0.3f - frame * 1.2f);
                c = b > 1.0f ? P_FOG_HI : b > -0.2f ? P_FOG : P_FOG_DK;
                if ((h & 63) == 0) c = P_PURP_HI;
                break;
            }
            default:
                c = P_INK;
            }
            d[y * TS + x] = c;
        }
}

/* text tiles: '.' shows the ground below them */
static const vpal_t VP_LAND = {{0, P_GRASS_HI, P_GRASS, P_GRASS_DK, P_STONE_HI, P_STONE, P_STONE_DK, P_STONE_DEEP,
                                P_DIRT, P_DIRT_DK}};

static const char *const T_TREE[16] = {
    ".....kkkkkk.....",
    "...kkGGGGGGkk...",
    "..kGGGeGGGGeeEk.",
    ".kGGeeeeeeeeEEk.",
    ".kGeGGeeeeeEEEk.",
    "kGeeeeGGeeeEEEEk",
    "keeeeeeeeeeEEEEk",
    "keeeGeeeeeEEEEEk",
    ".keeeeeeeeEEEEk.",
    ".kEEeeeeeEEEEEk.",
    "..kEEEEEEEEEEk..",
    "...kkkWnnNkkk...",
    ".....kWnnNk.....",
    ".....kWnnNk.....",
    "....kNWnnNNk....",
    "....kkkkkkkk....",
};
static const char *const T_HILL[16] = {
    "................",
    "................",
    "................",
    "......kkkk......",
    "....kk1111kk....",
    "...k11112222k...",
    "..k1112222222k..",
    "..k1122222223k..",
    ".k112222222233k.",
    ".k122222222333k.",
    ".k222222223333k.",
    "k12222222333333k",
    "k22222223333333k",
    "k22222233333333k",
    ".kkkkkkkkkkkkkk.",
    "................",
};
static const char *const T_MOUNTAIN[16] = {
    ".......kk.......",
    "......kwwk......",
    ".....kwwwLk.....",
    "....kwwwLL5k....",
    "....kwwL4556k...",
    "...kL44455566k..",
    "..k44445555666k.",
    "..k44455556666k.",
    ".k4445555566677k",
    ".k4455555666677k",
    "k44555556666677k",
    "k45555566666677k",
    "k45555666666777k",
    "k55556666667777k",
    "k66666666777777k",
    "kkkkkkkkkkkkkkkk",
};
static const char *const T_TOWNART[16] = {
    "......kkkk......",
    ".....kRrrRk.....",
    "....kRrrrrrk....",
    "...kRrrrrrrrk...",
    ".kkRrrrrrrrrrkk.",
    "k4kkkkkkkkkkkk4k",
    "k4kbbkYkkYkbk44k",
    "k4kbbkYkkYkbk54k",
    "k4kbbbbbbbbbk55k",
    "k4kbbkYbbYkbb55k",
    "k4kbbbbnnbbbb55k",
    "k45kbbkNNkbbk65k",
    "k455kbbNNbbk665k",
    "k555kkkkkkkk666k",
    "kkkkkkkkkkkkkkkk",
    "................",
};
static const char *const T_CAVEART[16] = {
    "................",
    "................",
    "......kkkk......",
    "....kk4455kk....",
    "...k44455556k...",
    "..k4455555566k..",
    "..k455kkkk566k..",
    ".k455kxxxxk666k.",
    ".k45kxxxxxxk66k.",
    ".k55kxxxxxxk67k.",
    "k455kxxxxxxk667k",
    "k555kxxxxxxk677k",
    "k556kxxxxxxk677k",
    "kkkkk888888kkkkk",
    ".....88888......",
    "................",
};
static const char *const T_PEAKART[16] = {
    "......kkkk......",
    ".....kgddgk.....",
    "....kgdkkdgk....",
    "....kdkOOkdk....",
    "...kgdkookddk...",
    "...kgddkkdddk...",
    "..kgdddddddddk..",
    "..kgddddddddddk.",
    ".kgddduuuddddk..",
    ".kgddkuoukdddk..",
    "kgdddkxoxkdddddk",
    "kgdddkxxxkdddddk",
    "kddddkxxxkdddddk",
    "kkkkkkkkkkkkkkkk",
    "................",
    "................",
};
static const char *const T_SPIREART[16] = {
    ".......k........",
    "......kMk.......",
    ".....kMmjk......",
    "....kMmMjjk.....",
    "....kjMmjjk.....",
    "...kMjmYmmjk....",
    "...kmMkykmjk....",
    "...kjmmmmjjk....",
    "..kMjmmMmjjjk...",
    "..kjmMkkmjjjk...",
    "..kmmkxxxkmjk...",
    ".kjmmkxxxkmjjk..",
    ".kjmkxxxxxkmjk..",
    ".kjjkxxxxxkjkk..",
    ".kkkkkkkkkkkkk..",
    "................",
};
static const char *const T_BRIDGEART[16] = {
    "kkkkkkkkkkkkkkkk",
    "WWWWWWWWWWWWWWWW",
    "kkkkkkkkkkkkkkkk",
    "nnNknnNknnNknnNk",
    "WnNkWnNkWnNkWnNk",
    "nnNknnNknnNknnNk",
    "WnNkWnNkWnNkWnNk",
    "nnNknnNknnNknnNk",
    "WnNkWnNkWnNkWnNk",
    "nnNknnNknnNknnNk",
    "WnNkWnNkWnNkWnNk",
    "nnNknnNknnNknnNk",
    "kkkkkkkkkkkkkkkk",
    "WWWWWWWWWWWWWWWW",
    "kkkkkkkkkkkkkkkk",
    "................",
};

/* dungeon tiles: 1-4 the stone ramp, 5-6 the moss or glow of the dungeon, 7 its torchlight */
static const char *const T_FLOORART[16] = {
    "2333333423333333",
    "3333333433333333",
    "3333333433333353",
    "3333333433333333",
    "3333333433333333",
    "4444444444444444",
    "3334233333334233",
    "3334333333334333",
    "3334333353334333",
    "3334333333334333",
    "3334333333334333",
    "4444444444444444",
    "3333333334233333",
    "3353333334333333",
    "3333333334333333",
    "4444444444444444",
};
static const char *const T_WALLTOP[16] = {
    "6666666666666666",
    "6676666666667666",
    "6666666766666666",
    "6666666666666666",
    "6666766666666676",
    "6666666666666666",
    "6666666666766666",
    "6766666666666666",
    "6666666666666666",
    "6666667666666666",
    "6666666666666766",
    "6666666666666666",
    "6676666676666666",
    "6666666666666666",
    "6666666666667666",
    "6666666666666666",
};
static const char *const T_WALLFACE[16] = {
    "1111111111111111",
    "1111111311111111",
    "2222222322222222",
    "2222222322222222",
    "3333333333333333",
    "1113111111111311",
    "2223222222222322",
    "2223225222222322",
    "3333333333333333",
    "1111111311111111",
    "2222222322225222",
    "2222222322222222",
    "3333333333333333",
    "2223222222222322",
    "3333333333333333",
    "kkkkkkkkkkkkkkkk",
};
static const char *const T_DOWNART[16] = {
    "kkkkkkkkkkkkkkkk",
    "k44444444444444k",
    "k4kkkkkkkkkkkk4k",
    "k4k1111111111k4k",
    "k4kkkkkkkkkkkk4k",
    "k4k2222222222k4k",
    "k4kkkkkkkkkkkk4k",
    "k4k3333333333k4k",
    "k4kkkkkkkkkkkk4k",
    "k4kxxxxxxxxxxk4k",
    "k4kkkkkkkkkkkk4k",
    "k4kxxxxxxxxxxk4k",
    "k4kkkkkkkkkkkk4k",
    "k4kxxxxxxxxxxk4k",
    "k44444444444444k",
    "kkkkkkkkkkkkkkkk",
};
static const char *const T_UPART[16] = {
    "................",
    "....kk....kk....",
    "....kWkkkkWk....",
    "....kWnnnnWk....",
    "....kWkkkkWk....",
    "....kWk..kWk....",
    "....kWkkkkWk....",
    "....kWnnnnWk....",
    "....kWkkkkWk....",
    "....kWk..kWk....",
    "....kWkkkkWk....",
    "....kWnnnnWk....",
    "....kWkkkkWk....",
    "....kWk..kWk....",
    "....kNk..kNk....",
    "................",
};
static const char *const T_CHESTART[16] = {
    "................",
    "................",
    "................",
    "...kkkkkkkkkk...",
    "..kWWWWWWWWWWk..",
    "..kWnnnnnnnnNk..",
    "..kyyyyyyyyyyk..",
    "..kkkkkYzkkkkk..",
    "..kWnnnkykWnNk..",
    "..kWnnnkkkWnNk..",
    "..knnnnnnnnnNk..",
    "..kyyyyyyyyyyk..",
    "..kkkkkkkkkkkk..",
    "...xxxxxxxxxx...",
    "................",
    "................",
};
static const char *const T_CHESTOPENART[16] = {
    "................",
    "...kkkkkkkkkk...",
    "..kNNNNNNNNNNk..",
    "..knnnnnnnnnnk..",
    "..kyyyyyyyyyyk..",
    "..kkkkkkkkkkkk..",
    "..kxxxxxxxxxxk..",
    "..kkkkkkkkkkkk..",
    "..kWnnnkykWnNk..",
    "..kWnnnkkkWnNk..",
    "..knnnnnnnnnNk..",
    "..kyyyyyyyyyyk..",
    "..kkkkkkkkkkkk..",
    "...xxxxxxxxxx...",
    "................",
    "................",
};
static const char *const T_ALTARART[16] = {
    "................",
    "................",
    "......kkkk......",
    ".....kddddk.....",
    ".....kdxxdk.....",
    ".....kdxxdk.....",
    "......kddk......",
    ".....kkyykk.....",
    "......kyzk......",
    "....kkkyzkkk....",
    "...k11111111k...",
    "...k22222222k...",
    "..kk33333333kk..",
    "..k1111111111k..",
    "..kkkkkkkkkkkk..",
    "...xxxxxxxxxx...",
};
static const char *const T_SPRINGART[2][16] = {{
    "................",
    "................",
    "................",
    ".......I........",
    "................",
    "....kkkkkkkk....",
    "..kk11111111kk..",
    ".k1kkkkkkkkkk1k.",
    ".k1kAIAaaaaak1k.",
    ".k1kaaaAaaDak1k.",
    ".k1kDaaaaaDDk1k.",
    ".k22kkkkkkkk22k.",
    "..k3322222233k..",
    "...kk333333kk...",
    ".....kkkkkk.....",
    "....xxxxxxxx....",
}, {
    "................",
    "................",
    ".........I......",
    "................",
    "........I.......",
    "....kkkkkkkk....",
    "..kk11111111kk..",
    ".k1kkkkkkkkkk1k.",
    ".k1kaaaaAIaak1k.",
    ".k1kaAaaaaDak1k.",
    ".k1kDaaaaaDDk1k.",
    ".k22kkkkkkkk22k.",
    "..k3322222233k..",
    "...kk333333kk...",
    ".....kkkkkk.....",
    "....xxxxxxxx....",
}};
static const char *const T_ALTARLITART[2][16] = {{
    "......kOk.......",
    ".....kOYOk......",
    "......kkkk......",
    ".....kYOOYk.....",
    ".....kOYYOk.....",
    ".....kYOOYk.....",
    "......kYYk......",
    ".....kkyykk.....",
    "......kyzk......",
    "....kkkyzkkk....",
    "...k11111111k...",
    "...k22222222k...",
    "..kk33333333kk..",
    "..k1111111111k..",
    "..kkkkkkkkkkkk..",
    "...xxxxxxxxxx...",
}, {
    ".......kOk......",
    "......kOYOk.....",
    "......kkkk......",
    ".....kOYYOk.....",
    ".....kYOOYk.....",
    ".....kOYYOk.....",
    "......kYYk......",
    ".....kkyykk.....",
    "......kyzk......",
    "....kkkyzkkk....",
    "...k11111111k...",
    "...k22222222k...",
    "..kk33333333kk..",
    "..k1111111111k..",
    "..kkkkkkkkkkkk..",
    "...xxxxxxxxxx...",
}};

/* stone ramp per dungeon: moss green, sea blue, scorched red, hollow purple */
static const vpal_t VP_DUNGEON[NDUNGEON] = {   /* 1-3 brick and floor, 4 joints, 5 accent, 6-7 wall tops */
    {{0, P_STONE_HI, P_STONE, P_STONE_DK, P_STONE_DEEP, P_MOSS, P_SHADOW, P_STONE_DEEP, 0, 0}},
    {{0, P_TEAL_HI, P_TEAL_DK, P_BLUE_DK, P_NIGHT_HI, P_WATER_HI, P_NIGHT, P_BLUE_DK, 0, 0}},
    {{0, P_FIRE_DK, P_RED_DK, P_WOOD_DK, P_SHADOW, P_LAVA, P_INK, P_RED_DK, 0, 0}},
    {{0, P_PURP, P_PURP_DK, P_FOG_DK, P_NIGHT, P_PURP_HI, P_INK, P_NIGHT_HI, 0, 0}},
};

static void overlay(uint8_t *dst, const uint8_t *top)
{
    for (int i = 0; i < TS * TS; i++)
        if (top[i]) dst[i] = top[i];
}

static void text_tile(int t, const char *const *rows, const vpal_t *v, int base)
{
    static uint8_t img[TS * TS];
    build(rows, TS, TS, v, img);
    for (int f = 0; f < 2; f++) {
        memcpy(art_obj[t][f], img, TS * TS);
        if (base >= 0) memcpy(art_tile[t][f], art_tile[base][f], TS * TS);
        else memset(art_tile[t][f], 0, TS * TS);
        overlay(art_tile[t][f], img);
    }
}

void art_dungeon(int d)
{
    const vpal_t *v = &VP_DUNGEON[d < 0 ? 0 : d % NDUNGEON];
    text_tile(T_FLOOR, T_FLOORART, v, -1);
    text_tile(T_WALL, T_WALLTOP, v, -1);
    static uint8_t face[TS * TS];
    build(T_WALLFACE, TS, TS, v, face);
    memcpy(art_tile[T_WALL][1], face, TS * TS);   /* frame 1 of a wall is its face (drawn above floor) */
    text_tile(T_DOWN, T_DOWNART, v, T_FLOOR);
    text_tile(T_UP, T_UPART, v, T_FLOOR);
    text_tile(T_CHEST, T_CHESTART, v, T_FLOOR);
    text_tile(T_CHEST_OPEN, T_CHESTOPENART, v, T_FLOOR);
    text_tile(T_ALTAR, T_ALTARART, v, T_FLOOR);
    static uint8_t lit[TS * TS];
    for (int f = 0; f < 2; f++) {
        memcpy(art_tile[T_SPRING][f], art_tile[T_FLOOR][0], TS * TS);
        build(T_SPRINGART[f], TS, TS, v, lit);
        memcpy(art_obj[T_SPRING][f], lit, TS * TS);
        overlay(art_tile[T_SPRING][f], lit);
        memcpy(art_tile[T_ALTAR_LIT][f], art_tile[T_FLOOR][0], TS * TS);
        build(T_ALTARLITART[f], TS, TS, v, lit);
        memcpy(art_obj[T_ALTAR_LIT][f], lit, TS * TS);
        overlay(art_tile[T_ALTAR_LIT][f], lit);
    }
}

/* ------------------------------------------------------------------ the party (Final Fantasy Hero Archetypes) */

/* 1-3 armour or robe, 4-6 cloth/trim, 7 glow/plume, 8 hair, 9 shade accent */
static const vpal_t VP_HERO[NHERO] = {
    {{0, P_WHITE, P_LGREY, P_DGREY, P_BLUE_HI, P_BLUE, P_BLUE_DK, P_RED, P_HAIR_BR, P_RED_DK}},
    {{0, P_BLUE_HI, P_BLUE, P_BLUE_DK, P_PURP_HI, P_PURP, P_PURP_DK, P_TEAL_HI, P_HAIR_BK, P_GOLD}},
    {{0, P_WHITE, P_LGREY, P_GREY, P_RED_HI, P_RED, P_RED_DK, P_GOLD_HI, P_HAIR_BL, P_FIRE}},
};

/* BRAM: Final Fantasy Paladin Knight — gleaming steel crest, crimson cape, gold pauldrons, broadsword */
static const char *const H_BRAM[2][16] = {{
    "......kk77k.....",
    ".....k7779k.....",
    "....kk1112kk....",
    "...k111y1222k...",
    "...k21111223k...",
    "...k2kFssFk3k...",
    "...k3kskskk3k...",
    "....kksssskk....",
    "..kykk5445k7kk..",
    ".k1y2k5y45k279k.",
    ".k122k6545k229k.",
    ".kssk655556kssk.",
    "..kkk65kk56kkk..",
    "....k6k..k6k....",
    "....k3k..k3k....",
    "....kkk..kkk....",
}, {
    "kw....kk77k.....",
    "kLw..k7779k.....",
    ".kLwkk1112kk....",
    "..kLwk1y1222k...",
    "...kLw111223k...",
    "...kyyFssFk3k...",
    "..kyysskskk3k...",
    "...ksksssskk....",
    "...kyk5445k7kk..",
    "...k2k5y45k279k.",
    "....kk6545k229k.",
    "....k655556kssk.",
    "....k65kk56kkk..",
    "....k6k..k6k....",
    "....k3k..k3k....",
    "....kkk..kkk....",
}};
/* SABLE: Classic Final Fantasy Black Mage — curved pointed wizard hat, shadowed face w/ glowing gold eyes, crystal staff */
static const char *const H_SABLE[2][16] = {{
    ".........kk.....",
    "........k9yk....",
    ".......k9yyk....",
    "......k9yyyzk...",
    ".....k9yyyzkk...",
    "...kk9yyyyzzkk..",
    "..kyyyyyyyzzzzk.",
    "...kkkkkkkkkk...",
    "...kxxYxxYxxk...",
    "...kxxxxxxxxk...",
    "....kk2222kk....",
    "..kk125yy521kk..",
    ".k112255552233k.",
    ".ksk222552223sk.",
    "..kk22333322kk..",
    "...kkkkkkkkkk...",
}, {
    ".........kk..k7k",
    "........k9ykk7w7",
    ".......k9yyk.k7k",
    "......k9yyyzk.n.",
    ".....k9yyyzkk.n.",
    "...kk9yyyyzzkkn.",
    "..kyyyyyyyzzzzn.",
    "...kkkkkkkkkk.n.",
    "...kxxYxxYxxk.n.",
    "...kxxxxxxxxk.n.",
    "....kk2222kk..n.",
    "..kk125yy521k.n.",
    ".k11225555223ksk",
    ".ksk22255222kkn.",
    "..kk22333322k.n.",
    "...kkkkkkkkkk...",
}};
/* WREN: Classic Final Fantasy White Mage — alabaster hood w/ iconic crimson chevron trim + golden Lantern Staff */
static const char *const H_WREN[2][16] = {{
    ".....kkkkkk.....",
    "...kk111111kk...",
    "..k1155115512k..",
    "..k1511111152k..",
    "..k11k8888k12k..",
    "..k1k8FssF8k2k..",
    "..k1kskssksk2k..",
    "..k2kssSSssk3k..",
    "..k5kkSSSSkk5k..",
    "..kk15k11k52kk..",
    ".k112k1551k211k.",
    ".kssk112211kk7k.",
    "..kkk125521kOwOk",
    "....k152253k979k",
    "....kkk33kkk.k..",
    "......kkkk......",
}, {
    ".....kkkkkk..k..",
    "...kk111111k979.",
    "..k11551155kOwO.",
    "..k151111112k7k.",
    "..k11k8888k1ksk.",
    "..k1k8FssF8k2kk.",
    "..k1kskssksk2k..",
    "..k2kssSSssk3k..",
    "..k5kkSSSSkk5k..",
    "..kk15k11k52kk..",
    ".k112k1551k21k..",
    ".kssk112211kk...",
    "..kkk125521k....",
    "....k152253k....",
    "....kkk33kkk....",
    "......kkkk......",
}};

/* Field UP and SIDE walk frames for all 3 Final Fantasy heroes (Bram, Sable, Wren) */
static const char *const W_UP_ALL[NHERO][16] = {
    { /* BRAM back view: helmet + billowing crimson knight cape */
        "......kk77k.....",
        ".....k7779k.....",
        "....kk1112kk....",
        "...k11112222k...",
        "...k12222223k...",
        "...k22222233k...",
        "...k22222233k...",
        "....kk3333kk....",
        "..kykk7777kykk..",
        ".k1y2k7779k2y1k.",
        ".k122k7799k221k.",
        ".kssk779999kssk.",
        "..kkk799999kkk..",
        "....k6kkkk6k....",
        "....k3k..k3k....",
        "....kkk..kkk....",
    },
    { /* SABLE back view: pointed golden-ochre wizard hat + indigo robe */
        ".........kk.....",
        "........k9yk....",
        ".......k9yyk....",
        "......k9yyyzk...",
        ".....k9yyyzkk...",
        "...kk9yyyyzzkk..",
        "..kyyyyyyyzzzzk.",
        "...kkzzzzzzkk...",
        "...k22222222k...",
        "....k222222k....",
        "....kk2222kk....",
        "..kk12222221kk..",
        ".k112255552233k.",
        ".ksk222552223sk.",
        "..kk22333322kk..",
        "...kkkkkkkkkk...",
    },
    { /* WREN back view: crimson-trimmed white mage hood & cloak */
        ".....kkkkkk.....",
        "...kk111111kk...",
        "..k1111111112k..",
        "..k1155115512k..",
        "..k1511111152k..",
        "..k1111111122k..",
        "..k1122222223k..",
        "..k2222222233k..",
        "..k5kk2222kk5k..",
        "..kk15111152kk..",
        ".k112k1551k211k.",
        ".kssk112211kssk.",
        "..kkk125521kkk..",
        "....k152253k....",
        "....kkk33kkk....",
        "......kkkk......",
    },
};
static const char *const W_SIDE_ALL[NHERO][2][16] = {
    {{ /* BRAM side stride 0 */
        "......k77k......",
        ".....k7797k.....",
        "....kk111kk.....",
        "...k111y122k....",
        "...k12222223k...",
        "...k22222Fssk...",
        "...k22222sksk...",
        "...k3332sssSk...",
        "...k7kk33SSkk...",
        "...k7yk555k.....",
        "..k79yk5455k....",
        "..k792k5455k....",
        "...kkkksssk.....",
        "....k66kk66k....",
        "...k33k..k33k...",
        "...kkk....kkk...",
    }, { /* BRAM side stride 1 */
        "................",
        "......k77k......",
        ".....k7797k.....",
        "....kk111kk.....",
        "...k111y122k....",
        "...k12222223k...",
        "...k22222Fssk...",
        "...k22222sksk...",
        "...k3332sssSk...",
        "...k7kk33SSkk...",
        "...k7yk555k.....",
        "..k79yk5455k....",
        "..k792ksssk.....",
        ".....k6666k.....",
        ".....k3k3k......",
        ".....kkkkk......",
    }},
    {{ /* SABLE side stride 0 */
        ".....kk.........",
        "....k9yk........",
        "....k9yyk.......",
        "....k9yyykk.....",
        "....kk9yyzzk....",
        "..kk9yyyyzzzk...",
        ".kyyyyyyyzzzzk..",
        "...kkkkkkkkkk...",
        "....kxxxxYxxk...",
        "....kxxxxxxxk...",
        ".....kk222kk....",
        "....k122552k....",
        "...k12225522k...",
        "...k2222552sk...",
        "...kk223322kk...",
        "....kkkkkkkk....",
    }, { /* SABLE side stride 1 */
        "................",
        ".....kk.........",
        "....k9yk........",
        "....k9yyk.......",
        "....k9yyykk.....",
        "....kk9yyzzk....",
        "..kk9yyyyzzzk...",
        ".kyyyyyyyzzzzk..",
        "...kkkkkkkkkk...",
        "....kxxxxYxxk...",
        "....kxxxxxxxk...",
        ".....kk222kk....",
        "....k122552k....",
        "...k12225522k...",
        "....k223322k....",
        ".....kkkkkk.....",
    }},
    {{ /* WREN side stride 0 */
        ".....kkkkk......",
        "...kk11111kk....",
        "..k115511112k...",
        "..k151111882k...",
        "..k111118Fssk...",
        "..k111228sksk...",
        "..k112222ssSk...",
        "..k22222kkSk....",
        "...k511155k.....",
        "...k1121512k....",
        "...k122151sk....",
        "...k122222kk....",
        "...k152252k.....",
        "....k22kk22k....",
        "...k33k..k33k...",
        "...kkk....kkk...",
    }, { /* WREN side stride 1 */
        "................",
        ".....kkkkk......",
        "...kk11111kk....",
        "..k115511112k...",
        "..k151111882k...",
        "..k111118Fssk...",
        "..k111228sksk...",
        "..k112222ssSk...",
        "..k22222kkSk....",
        "...k511155k.....",
        "...k1121512k....",
        "...k122151sk....",
        "...k152252k.....",
        "....k22222k.....",
        ".....k3k3k......",
        ".....kkkkk......",
    }},
};

/* ------------------------------------------------------------------ monsters */

/* 1-3 body, 4-6 second colour, 7 eyes, 8-9 extra */
typedef struct {
    uint8_t size;   /* FOE_W or BOSS_W */
    const char *const *rows;
} fam_art_t;

static const char *const M_BLOB[24] = {
    "............",
    "............",
    "............",
    "............",
    "............",
    "............",
    "..........kk",
    "........kk11",
    "......kk1111",
    ".....k11ww11",
    "....k11ww111",
    "....k1ww1111",
    "...k11111111",
    "...k1111kkk1",
    "..k1111k77wk",
    "..k1111k7kkk",
    ".k11111kkkk1",
    ".k2111111111",
    ".k2211111111",
    ".k22211111kk",
    "..k22221111k",
    "..k2k2222222",
    "...k.kk2k222",
    "......k.kkkk",
};
static const char *const M_BAT[24] = {
    "............",
    "............",
    "............",
    "............",
    "............",
    "........k...",
    "........kk..",
    "........k1k.",
    "kk......k1kk",
    "k1kk.....k11",
    "k111kk...k11",
    ".k11111kk1k7",
    ".k1121111k17",
    ".k12221111k1",
    "..k2k22211k1",
    "..kk.k2221k1",
    "..k...kk2211",
    "........kk2w",
    "..........kk",
    "...........k",
    "............",
    "............",
    "............",
    "............",
};
static const char *const M_WOLF[24] = {
    "............",
    "............",
    "..k.........",
    "..kk........",
    "..k4k.......",
    "..k44k......",
    "..k144k.....",
    "..k1144kkkkk",
    "..k111111111",
    ".k1111111111",
    ".k11kk111111",
    ".k1k77kk1111",
    ".k11kkk11111",
    ".k21111111bb",
    "..k22111bbbb",
    "..k2221bbbkk",
    "...k222kbbkk",
    "..k4kk22kbww",
    ".k44kk222kkk",
    ".k4k.k222222",
    "..k.k2222222",
    "....k22k2222",
    "....kkk..k22",
    "..........kk",
};
static const char *const M_SHROOM[24] = {
    "............",
    "............",
    "............",
    ".......kkkkk",
    ".....kk11111",
    "....k111ww11",
    "...k11ww1111",
    "..k111w11111",
    "..k111111ww1",
    ".k1111111ww1",
    ".k2211111111",
    ".k2222211111",
    ".kkk22222222",
    "....kkkkkkkk",
    ".....kbbbbbb",
    ".....kbbbkkb",
    ".....kbbbk7k",
    ".....kbbbbbb",
    ".....kBbbbbk",
    ".....kBBbbbb",
    "......kBBbbb",
    ".....kk4kkkk",
    "....k444k...",
    "....kkkk....",
};
static const char *const M_WISP[24] = {
    "............",
    "...........k",
    "..........k1",
    ".........k1w",
    "........k11w",
    ".......k11w1",
    "......k11111",
    ".....k111111",
    "....k1111111",
    "....k111kkk1",
    "...k1111k7k1",
    "...k1111kkk1",
    "...k22111111",
    "...k22211111",
    "...k22211kk1",
    "....k2221111",
    "....k2222111",
    ".....k222222",
    "......k22k22",
    ".....k22k.k2",
    ".....k2k...k",
    "......k.....",
    "............",
    "............",
};
static const char *const M_CRAB[24] = {
    "............",
    "............",
    "............",
    ".kkk........",
    "k111k.......",
    "k1kk1k......",
    "k1k.k1k.....",
    "k11kk11k....",
    ".k111111k...",
    "..k2211k....",
    "...kk22k..kk",
    ".....k2k.k7w",
    "......kk.k77",
    ".....kk..kkk",
    "....k111kk11",
    "...k11w11111",
    "..k1111111k1",
    "..k222111111",
    "..k22222221k",
    "...kk2222222",
    "..k2kkkkkkkk",
    ".k2k.k2k.k2k",
    ".kk..kk..kk.",
    "............",
};
static const char *const M_BONES[24] = {
    "............",
    "............",
    "........kkkk",
    ".......k4444",
    "......k44444",
    "......k4kkkk",
    "......kbbbbb",
    "......kbkkkb",
    "......kbk7kb",
    "......kbkkkb",
    ".......kbbbb",
    ".......kbkbk",
    ".....kkkkkkk",
    "....k44kbbbb",
    "...k444kbkkk",
    "...kbbkkbbbb",
    "...kbk.kbkkk",
    "...kbk.kbbbb",
    "...kbk..kkkk",
    "...kbk..k5kk",
    "....k...kbk.",
    "........kbk.",
    "........kbk.",
    ".......kkkk.",
};
static const char *const M_SERPENT[24] = {
    "............",
    ".......kk...",
    "......k4kkkk",
    "......k4k111",
    "......kk1111",
    "......k11w11",
    ".....k111kk1",
    ".....k11k77k",
    ".....k111kk1",
    ".....k221111",
    "......k22111",
    "......kkk2ww",
    ".........kk4",
    "...kkkkk..k4",
    "..k11111kk44",
    ".k1111ww1k44",
    ".k122221111k",
    ".k12kk222111",
    "..k1k..kk222",
    "..k11kkkk222",
    "...k2211111k",
    "....kk222222",
    "......kkkkkk",
    "............",
};
static const char *const M_IMP[24] = {
    "............",
    "............",
    "....k.......",
    "....kk......",
    ".....k4k....",
    ".....k44kkkk",
    "......k11111",
    ".....k111111",
    ".....k11kk11",
    ".kk..k1k77k1",
    "k44k.k11kk11",
    "k444kk111111",
    ".k4444k1kwkw",
    "..k4444kk111",
    "...k44k11111",
    "....kk122111",
    ".....k122221",
    "....k1k12222",
    "....kk.k2222",
    ".......k22k2",
    "......k22kk2",
    "......kkk..k",
    "............",
    "............",
};
static const char *const M_GOLEM[24] = {
    "............",
    "............",
    "........kkkk",
    ".......k1111",
    "......k11111",
    "......k1kkkk",
    "......k1k777",
    "......k1kkkk",
    "...kkkk11111",
    "..k11111k111",
    ".k111111k122",
    ".k111211k122",
    ".k122222k222",
    ".k1kkkkk2222",
    ".k1k...k2222",
    "k11k...k2232",
    "k111k..k2222",
    "k122k..k2223",
    "k222k..kk222",
    ".kkk..k1112k",
    "......k1222k",
    ".....k12222k",
    ".....kkkkkkk",
    "............",
};

static const char *const B_TOAD[32] = {
    "................",
    "................",
    "................",
    "................",
    "................",
    "................",
    "........kkkk....",
    ".......k4444k...",
    "......k44ww44k..",
    "......k4wkkw4k..",
    "......k4k77k4kkk",
    ".....kk4kkkk4k11",
    "....k114kkkk4k11",
    "...k111k4444k111",
    "..k11111kkkk1111",
    "..k1155111111111",
    ".k111551111kkkkk",
    ".k11111111k99999",
    ".k1111111k999999",
    "k11111111k999999",
    "k2111111111kkkkk",
    "k2215511111kkkkk",
    "k2221111111bbbbb",
    "k2222111111kkkkk",
    "k22222111111kkkk",
    ".k2222221111111k",
    ".k22k222222k2222",
    ".k2kk222222kk222",
    "..kk.kk2222k.k22",
    "......kkkkk..kkk",
    "................",
    "................",
};
static const char *const B_HULK[32] = {
    "................",
    "................",
    "................",
    "...........kkkkk",
    ".........kk44444",
    "........k4445444",
    ".......k44454444",
    "......k444544444",
    "......k445444kkk",
    ".....kk444444k77",
    "....k11k4444kk77",
    "...k111kk444k111",
    "..k1111111kkk111",
    ".k111w1111111111",
    ".k11ww111k111111",
    "k1111111k1111kkk",
    "k1111111k111k666",
    "k1111111k111k6w6",
    "k2211111k111k666",
    "k2222111k211kkkk",
    "k22222kkk2221111",
    ".k222k..k2222111",
    ".k22k...k2222222",
    ".k22k...k22kkkkk",
    "..kk....k22k....",
    "........k22k....",
    ".......k222k....",
    ".......k2222k...",
    ".......kkkkkk...",
    "................",
    "................",
    "................",
};
static const char *const B_DRAKE[32] = {
    "................",
    "................",
    "k...............",
    "kk.........k....",
    "k1k........kk...",
    "k11k.......k4k..",
    "k111k......k44kk",
    "k1111k......k44k",
    "k11111k.....kk11",
    "k221111k...k1111",
    "k2221111k.k1111k",
    "k22221111k11117k",
    "k222221111k1111k",
    "k2k222211111k111",
    "kk.k22221111kkk1",
    "k...k2222111kwkw",
    "....kk2222k11111",
    "......kk2k111k55",
    "........kk111k55",
    "........k1111k55",
    ".......k11111k55",
    ".......k11111k55",
    "......k111111k55",
    "......k111111k55",
    "......k2111111k5",
    ".....k22111111k5",
    ".....k221kk111kk",
    ".....k22k..k11k.",
    "....k2k2k..k22k.",
    "....kkkk...kkkk.",
    "................",
    "................",
};
static const char *const B_KING[32] = {
    "........k.......",
    ".......kyk...k..",
    "......kYyk..kyk.",
    "......kYykkkyyk.",
    ".......kyyyyyrY.",
    ".......kkzzzzzY.",
    ".....kkk44444444",
    "....k44444455555",
    "...k44455kkkkkkk",
    "...k445kxxxxxxxx",
    "..k4445kxxxxxxxx",
    "..k445kxxxx7Y7xx",
    "..k445kxxxxx77xx",
    "..k445kxxxxxxxxx",
    "..k4455kxxxx44xx",
    "...k4455kkkkkkkk",
    "..kyk45555555555",
    ".kYykk11k5555kkk",
    "kYyyk1111kkkk111",
    "kzzk111111111111",
    ".kk1111111111kkk",
    ".k1111111111kYbb",
    ".k111111111kbbBk",
    "k211111111kbbBkb",
    "k22111111kkBBk11",
    "k221111111kkk111",
    "k222111114411111",
    "k222211144411111",
    "k222221114111111",
    "k222222111111111",
    ".kkkkkkkkkkkkkkk",
    "................",
};

static const fam_art_t FAM_ART[FAM_COUNT] = {
    [FAM_BLOB] = {FOE_W, M_BLOB},     [FAM_BAT] = {FOE_W, M_BAT},       [FAM_WOLF] = {FOE_W, M_WOLF},
    [FAM_SHROOM] = {FOE_W, M_SHROOM}, [FAM_WISP] = {FOE_W, M_WISP},     [FAM_CRAB] = {FOE_W, M_CRAB},
    [FAM_BONES] = {FOE_W, M_BONES},   [FAM_SERPENT] = {FOE_W, M_SERPENT}, [FAM_IMP] = {FOE_W, M_IMP},
    [FAM_GOLEM] = {FOE_W, M_GOLEM},   [FAM_TOAD] = {BOSS_W, B_TOAD},    [FAM_HULK] = {BOSS_W, B_HULK},
    [FAM_DRAKE] = {BOSS_W, B_DRAKE},  [FAM_KING] = {BOSS_W, B_KING},
};

/* palette swaps: [family][variant] */
static const vpal_t VP_FOE[FAM_COUNT][4] = {
    [FAM_BLOB] = {
        {{0, P_GRASS_HI, P_GRASS, P_GRASS_DK, 0, 0, 0, P_INK}},
        {{0, P_WATER_HI, P_WATER, P_WATER_DK, 0, 0, 0, P_INK}},
        {{0, P_FIRE_HI, P_FIRE, P_FIRE_DK, 0, 0, 0, P_INK}},
        {{0, P_PURP_HI, P_PURP, P_PURP_DK, 0, 0, 0, P_RED}},
    },
    [FAM_BAT] = {
        {{0, P_PURP_HI, P_PURP, P_PURP_DK, 0, 0, 0, P_RED_HI}},
        {{0, P_TEAL_HI, P_TEAL, P_TEAL_DK, 0, 0, 0, P_GOLD_HI}},
        {{0, P_RED_HI, P_RED, P_RED_DK, 0, 0, 0, P_GOLD_HI}},
    },
    [FAM_WOLF] = {
        {{0, P_WOOD_HI, P_WOOD, P_WOOD_DK, P_LEAF_HI, P_LEAF, P_LEAF_DK, P_GOLD_HI}},
        {{0, P_BLUE_HI, P_BLUE, P_BLUE_DK, P_WATER_HI, P_WATER, P_WATER_DK, P_GOLD_HI}},
        {{0, P_STONE, P_STONE_DK, P_STONE_DEEP, P_FIRE_HI, P_FIRE, P_FIRE_DK, P_FIRE_HI}},
    },
    [FAM_SHROOM] = {
        {{0, P_RED_HI, P_RED, P_RED_DK, P_LEAF_HI, P_LEAF, P_LEAF_DK, P_INK}},
    },
    [FAM_WISP] = {
        {{0, P_ICE_HI, P_ICE, P_ICE_DK, 0, 0, 0, P_BLUE_DK}},
        {{0, P_PURP_HI, P_FOG, P_FOG_DK, 0, 0, 0, P_RED_HI}},
    },
    [FAM_CRAB] = {
        {{0, P_RED_HI, P_RED, P_RED_DK, 0, 0, 0, P_INK}},
    },
    [FAM_BONES] = {
        {{0, 0, 0, 0, P_TEAL, P_TEAL_DK, 0, P_TEAL_HI}},
        {{0, 0, 0, 0, P_STONE_DK, P_RED_DK, 0, P_RED_HI}},
    },
    [FAM_SERPENT] = {
        {{0, P_TEAL_HI, P_TEAL, P_TEAL_DK, P_GOLD_HI, P_GOLD, P_GOLD_DK, P_RED}},
    },
    [FAM_IMP] = {
        {{0, P_RED_HI, P_RED, P_RED_DK, P_FIRE_DK, P_RED_DK, 0, P_GOLD_HI}},
        {{0, P_PURP_HI, P_PURP, P_PURP_DK, P_FOG, P_FOG_DK, 0, P_TEAL_HI}},
    },
    [FAM_GOLEM] = {
        {{0, P_DIRT_HI, P_DIRT, P_DIRT_DK, 0, 0, 0, P_FIRE_HI}},
        {{0, P_STONE_DK, P_STONE_DEEP, P_NIGHT, 0, 0, 0, P_PURP_HI}},
    },
    [FAM_TOAD] = {
        {{0, P_MOSS, P_LEAF_DK, P_SHADOW, P_GRASS_HI, P_GRASS, P_GRASS_DK, P_GOLD_HI, P_RED_DK, P_RED}},
    },
    [FAM_HULK] = {
        {{0, P_TEAL, P_TEAL_DK, P_DEEP, P_BONE, P_BONE_DK, P_PINK, P_GOLD_HI}},
    },
    [FAM_DRAKE] = {
        {{0, P_STONE, P_STONE_DK, P_STONE_DEEP, P_FIRE_HI, P_FIRE, P_FIRE_DK, P_FIRE_HI}},
    },
    [FAM_KING] = {
        {{0, P_FOG, P_FOG_DK, P_NIGHT, P_PURP_HI, P_PURP, P_PURP_DK, P_RED_HI}},
    },
};

int art_foe(int enemy, uint8_t *dst)
{
    const enemy_t *e = &ENEMIES[enemy];
    const fam_art_t *a = &FAM_ART[e->fam];
    build_mirror(a->rows, a->size, a->size, &VP_FOE[e->fam][e->var & 3], dst);
    return a->size;
}

/* ------------------------------------------------------------------ start */

void art_init(void)
{
    keys_init();
    static const uint8_t GROUNDS[] = {T_GRASS, T_FLOWERS, T_SAND, T_ROAD, T_SWAMP, T_ASH, T_SEA, T_DUSK1};
    for (unsigned i = 0; i < sizeof(GROUNDS); i++)
        for (int f = 0; f < 2; f++) ground(art_tile[GROUNDS[i]][f], GROUNDS[i], f);
    for (int f = 0; f < 2; f++) {
        memcpy(art_tile[T_DUSK2][f], art_tile[T_DUSK1][f], TS * TS);
        memcpy(art_tile[T_DUSK3][f], art_tile[T_DUSK1][f], TS * TS);
    }
    text_tile(T_FOREST, T_TREE, &VP_LAND, T_GRASS);
    text_tile(T_HILLS, T_HILL, &VP_LAND, T_GRASS);
    text_tile(T_MOUNT, T_MOUNTAIN, &VP_LAND, T_GRASS);
    text_tile(T_TOWN, T_TOWNART, &VP_LAND, T_GRASS);
    text_tile(T_CAVE, T_CAVEART, &VP_LAND, T_GRASS);
    text_tile(T_PEAK, T_PEAKART, &VP_LAND, T_ASH);
    text_tile(T_SPIRE, T_SPIREART, &VP_LAND, T_GRASS);
    text_tile(T_BRIDGE, T_BRIDGEART, &VP_LAND, T_SEA);
    art_dungeon(0);
    for (int h = 0; h < NHERO; h++) {
        const char *const(*src)[16] = h == HERO_BRAM ? H_BRAM : h == HERO_SABLE ? H_SABLE : H_WREN;
        for (int f = 0; f < 2; f++) build(src[f], 16, 16, &VP_HERO[h], art_hero[h][f]);
        /* walking for all 3 Final Fantasy heroes: front, back, and side (with two step frames) */
        memcpy(art_party_walk[h][0][0], art_hero[h][0], 256);
        build(W_UP_ALL[h], 16, 16, &VP_HERO[h], art_party_walk[h][1][0]);
        for (int d = 0; d < 2; d++)
            for (int k = 0; k < 2; k++) {
                uint8_t *o = art_party_walk[h][d][1 + k];
                memcpy(o, art_party_walk[h][d][0], 256);
                int x0 = k ? 8 : 0;   /* lift one leg: its bottom rows move up a pixel */
                for (int y = 13; y < 16; y++)
                    for (int x = x0; x < x0 + 8; x++) o[y * 16 + x] = y < 15 ? art_party_walk[h][d][0][(y + 1) * 16 + x] : 0;
            }
        build(W_SIDE_ALL[h][0], 16, 16, &VP_HERO[h], art_party_walk[h][2][0]);
        build(W_SIDE_ALL[h][1], 16, 16, &VP_HERO[h], art_party_walk[h][2][1]);
        memcpy(art_party_walk[h][2][2], art_party_walk[h][2][0], 256);
    }
    memcpy(art_walk, art_party_walk[HERO_BRAM], sizeof(art_walk));
}

// Lamplight's tables: the three heroes, their spells, items, gear, the monsters and where they live,
// the towns, and what the chests hold. Every name here is original to this game.
#include "game_int.h"

#define N 255   /* no foe */

/* ------------------------------------------------------------------ the party */

const hero_class_t CLASSES[NHERO] = {
    [HERO_BRAM] = {"BRAM", "KNIGHT",
                   /*   HP    MP   ATK  DEF  MAG  SPD */
                   {38, 6, 10, 6, 2, 7}, {10.5f, 1.5f, 2.3f, 1.7f, 0.5f, 0.8f}, 6,
                   {SP_CLEAVE, SP_SUNDER, SP_RALLY}, {4, 9, 14}},
    [HERO_SABLE] = {"SABLE", "MAGE",
                    {24, 12, 4, 3, 8, 10}, {6.0f, 4.2f, 1.0f, 1.0f, 2.4f, 1.0f}, 3,
                    {SP_SPARK, SP_FROST, SP_BOLT, SP_BLAZE, SP_HAIL, SP_STORM, SP_NOVA}, {1, 3, 5, 9, 12, 15, 20}},
    [HERO_WREN] = {"WREN", "CLERIC",
                   {28, 10, 6, 4, 6, 12}, {7.5f, 3.4f, 1.4f, 1.3f, 1.9f, 1.3f}, 3,
                   {SP_MEND, SP_CLEANSE, SP_LIGHT, SP_HYMN, SP_REKINDLE, SP_AEGIS}, {1, 4, 6, 10, 13, 17}},
};

const spell_t SPELLS[SP_COUNT] = {
    [SP_NONE] = {"", 0, 0, 0, 0, 0},
    /* Bram's skills: power is a percentage of an attack */
    [SP_CLEAVE] = {"CLEAVE", 4, SK_PHYS, TG_FOES, EL_NONE, 80},
    [SP_SUNDER] = {"SUNDER", 5, SK_PHYS, TG_FOE, EL_NONE, 130},   /* ignores defence */
    [SP_RALLY] = {"RALLY", 8, SK_RALLY, TG_ALLIES, EL_NONE, 0},
    /* Sable */
    [SP_SPARK] = {"SPARK", 2, SK_MAGIC, TG_FOE, EL_FIRE, 12},
    [SP_FROST] = {"FROST", 3, SK_MAGIC, TG_FOE, EL_ICE, 16},
    [SP_BOLT] = {"BOLT", 4, SK_MAGIC, TG_FOE, EL_BOLT, 20},
    [SP_BLAZE] = {"BLAZE", 7, SK_MAGIC, TG_FOES, EL_FIRE, 34},
    [SP_HAIL] = {"HAIL", 9, SK_MAGIC, TG_FOES, EL_ICE, 46},
    [SP_STORM] = {"STORM", 11, SK_MAGIC, TG_FOES, EL_BOLT, 60},
    [SP_NOVA] = {"NOVA", 18, SK_MAGIC, TG_FOES, EL_NONE, 110},
    /* Wren */
    [SP_MEND] = {"MEND", 3, SK_HEAL, TG_ALLY, EL_NONE, 30},
    [SP_CLEANSE] = {"CLEANSE", 2, SK_CURE, TG_ALLY, EL_NONE, 0},
    [SP_LIGHT] = {"LIGHT", 4, SK_MAGIC, TG_FOE, EL_HOLY, 24},
    [SP_HYMN] = {"HYMN", 9, SK_HEAL, TG_ALLIES, EL_NONE, 34},
    [SP_REKINDLE] = {"REKINDLE", 12, SK_REVIVE, TG_DEAD, EL_NONE, 50},
    [SP_AEGIS] = {"AEGIS", 8, SK_AEGIS, TG_ALLIES, EL_NONE, 0},
};

const item_t ITEMS[IT_COUNT] = {
    [IT_TONIC] = {"TONIC", "TONIC", 10, 60, SK_HEAL, TG_ALLY},
    [IT_DEW] = {"MANA DEW", "MANA DEW", 45, 25, SK_MAGIC, TG_ALLY},   /* restores MP */
    [IT_FEATHER] = {"EMBER FEATHER", "FEATHER", 120, 50, SK_REVIVE, TG_DEAD},
    [IT_ANTIDOTE] = {"ANTIDOTE", "ANTIDOTE", 8, 0, SK_CURE, TG_ALLY},
};

/* [hero][weapon, armour][tier]: tier 0 is worn at the start, 1-3 sold in Hearth, Brinewick and
 * Emberford, 4 found in chests */
const equip_t EQUIP[NHERO][2][NTIER] = {
    [HERO_BRAM] = {
        {{"SHORT SWORD", 0, 4, 0, 0}, {"IRON BLADE", 60, 9, 0, 0}, {"STEEL BLADE", 320, 16, 0, 0},
         {"CINDER EDGE", 900, 25, 0, 0}, {"DAWNBLADE", 0, 36, 0, 0}},
        {{"QUILTED VEST", 0, 0, 2, 0}, {"CHAIN SHIRT", 50, 0, 6, 0}, {"SCALE COAT", 280, 0, 11, 0},
         {"BRASS PLATE", 800, 0, 17, 0}, {"LAMPGUARD", 0, 0, 24, 0}},
    },
    [HERO_SABLE] = {
        {{"WILLOW ROD", 0, 1, 0, 2}, {"OAK STAFF", 45, 2, 0, 5}, {"CORAL STAFF", 260, 3, 0, 9},
         {"EMBER ROD", 760, 4, 0, 14}, {"STARWICK", 0, 6, 0, 20}},
        {{"WOOL ROBE", 0, 0, 1, 0}, {"SILK ROBE", 40, 0, 4, 0}, {"SEA CLOAK", 220, 0, 8, 0},
         {"ASH MANTLE", 680, 0, 12, 0}, {"DUSKVEIL", 0, 0, 17, 0}},
    },
    [HERO_WREN] = {
        {{"WOOD CLUB", 0, 3, 0, 1}, {"IRON MACE", 50, 7, 0, 3}, {"MOON MACE", 290, 12, 0, 6},
         {"SUN MACE", 820, 19, 0, 10}, {"HALO MACE", 0, 27, 0, 14}},
        {{"LINEN HABIT", 0, 0, 2, 0}, {"LEATHER COAT", 45, 0, 5, 0}, {"WARD COAT", 250, 0, 9, 0},
         {"SAINT MAIL", 740, 0, 14, 0}, {"GLOWMAIL", 0, 0, 20, 0}},
    },
};

uint32_t exp_for_level(int lv)
{
    uint32_t t = 0;
    for (int k = 1; k < lv; k++) t += (uint32_t)lroundf(9.0f * powf((float)k, 1.85f));
    return t;
}

/* ------------------------------------------------------------------ monsters */

const char *const FOE_SKILL_NAMES[FS_COUNT] = {
    "", "SPORES", "CHILL", "WAVE", "EMBER", "DARK", "TONGUE", "BELCH", "CRUSH", "RIPTIDE", "SHELL", "FIRE BREATH",
    "ROAR", "SNUFF",
};

#define F(e) ELB(EL_##e)
const enemy_t ENEMIES[E_COUNT] = {
    /*                 name           fam          var  hp  atk def mag spd ev  exp gold weak            resist   skill      %   skill2      drop        % */
    [E_GLOOP] =      {"GLOOP",       FAM_BLOB,    0,   16,  8,  2,  0,  4,  0,   4,   3, F(FIRE),        0,       FS_NONE,   0,  FS_NONE,    IT_TONIC,   10},
    [E_DUSKBAT] =    {"DUSKBAT",     FAM_BAT,     0,   12,  9,  1,  0, 14, 10,   5,   2, F(BOLT),        0,       FS_NONE,   0,  FS_NONE,    N,           0},
    [E_THORNWOLF] =  {"THORNWOLF",   FAM_WOLF,    0,   28, 12,  4,  0, 10,  4,   9,   6, F(FIRE),        0,       FS_NONE,   0,  FS_NONE,    IT_TONIC,   10},
    [E_SPORECAP] =   {"SPORECAP",    FAM_SHROOM,  0,   24,  9,  4,  6,  5,  0,   8,   6, F(FIRE),        0,       FS_SPORES, 30, FS_NONE,    IT_ANTIDOTE,15},
    [E_FOGWISP] =    {"FOGWISP",     FAM_WISP,    0,   20,  6,  6,  6,  9, 15,  10,   8, F(HOLY),        F(ICE),  FS_CHILL,  40, FS_NONE,    IT_DEW,      5},
    [E_BOGMAW] =     {"BOGMAW",      FAM_TOAD,    0,  560, 27,  8, 18,  9,  0, 120, 150, 0,              0,       FS_TONGUE, 25, FS_BELCH,   N,           0},
    [E_BRINEGLOOP] = {"BRINEGLOOP",  FAM_BLOB,    1,   50, 20, 10,  0,  6,  0,  30,  14, F(BOLT),        F(ICE),  FS_NONE,   0,  FS_NONE,    IT_TONIC,   12},
    [E_SHORECRAB] =  {"SHORECRAB",   FAM_CRAB,    0,   62, 24, 22,  0,  6,  0,  45,  20, F(BOLT),        F(ICE),  FS_NONE,   0,  FS_NONE,    N,           0},
    [E_REEFHOUND] =  {"REEFHOUND",   FAM_WOLF,    1,   58, 26, 12,  0, 14,  4,  42,  18, F(BOLT),        0,       FS_NONE,   0,  FS_NONE,    IT_TONIC,   10},
    [E_SEABAT] =     {"SEABAT",      FAM_BAT,     1,   38, 22,  8,  0, 18, 12,  32,  12, F(BOLT),        0,       FS_NONE,   0,  FS_NONE,    N,           0},
    [E_DROWNED] =    {"DROWNED",     FAM_BONES,   0,   82, 30, 16,  0,  8,  0,  60,  26, F(HOLY)|F(FIRE), F(ICE), FS_NONE,   0,  FS_NONE,    IT_ANTIDOTE,10},
    [E_SERPENT] =    {"SEA SERPENT", FAM_SERPENT, 0,   92, 28, 14, 20,  9,  0,  72,  32, F(BOLT),        F(FIRE), FS_WAVE,   30, FS_NONE,    IT_DEW,     10},
    [E_HULK] =       {"BRINE HULK",  FAM_HULK,    0, 1700, 52, 24, 38, 10,  0, 600, 500, F(BOLT),        F(ICE),  FS_CRUSH,  25, FS_RIPTIDE, N,           0},
    [E_MAGMAGLOOP] = {"MAGMAGLOOP",  FAM_BLOB,    2,  110, 40, 22,  0,  8,  0,  70,  30, F(ICE),         F(FIRE), FS_NONE,   0,  FS_NONE,    IT_TONIC,   12},
    [E_ASHHOUND] =   {"ASHHOUND",    FAM_WOLF,    2,  120, 46, 24,  0, 18,  4,  85,  36, F(ICE),         F(FIRE), FS_NONE,   0,  FS_NONE,    N,           0},
    [E_CINDERBAT] =  {"CINDERBAT",   FAM_BAT,     2,   82, 42, 18, 30, 22, 14,  75,  30, F(ICE),         F(FIRE), FS_EMBER,  25, FS_NONE,    N,           0},
    [E_EMBERIMP] =   {"EMBER IMP",   FAM_IMP,     0,  100, 36, 20, 40, 16,  6,  95,  48, F(ICE),         F(FIRE), FS_EMBER,  50, FS_NONE,    IT_DEW,     12},
    [E_CLAYGOLEM] =  {"CLAY GOLEM",  FAM_GOLEM,   0,  220, 56, 40,  0,  6,  0, 160,  64, F(ICE),         F(FIRE), FS_CRUSH,  20, FS_NONE,    IT_FEATHER,  6},
    [E_DRAKE] =      {"ASH DRAKE",   FAM_DRAKE,   0, 3000, 72, 34, 56, 14,  0,1500,1200, F(ICE),         F(FIRE), FS_BREATH, 30, FS_ROAR,    N,           0},
    [E_HOLLOWGLOOP]= {"HOLLOWGLOOP", FAM_BLOB,    3,  200, 60, 34, 30, 10,  0, 130,  52, F(HOLY),        0,       FS_DARK,   20, FS_NONE,    IT_TONIC,   15},
    [E_BONEKNIGHT] = {"BONE KNIGHT", FAM_BONES,   1,  260, 72, 46,  0, 12,  4, 190,  72, F(HOLY)|F(FIRE), F(ICE), FS_CRUSH,  20, FS_NONE,    IT_FEATHER,  6},
    [E_VOIDWISP] =   {"VOIDWISP",    FAM_WISP,    1,  160, 40, 40, 64, 16, 20, 170,  62, F(HOLY),        F(ICE),  FS_DARK,   50, FS_NONE,    IT_DEW,     12},
    [E_HOLLOWIMP] =  {"HOLLOW IMP",  FAM_IMP,     1,  180, 58, 34, 60, 20,  8, 165,  66, F(HOLY),        0,       FS_DARK,   40, FS_NONE,    IT_DEW,     10},
    [E_OBSIDIAN] =   {"OBSIDIAN",    FAM_GOLEM,   1,  360, 80, 60,  0,  8,  0, 280,  90, F(BOLT),        F(FIRE)|F(ICE), FS_CRUSH, 25, FS_NONE, IT_FEATHER,  8},
    [E_KING] =       {"HOLLOW KING", FAM_KING,    0, 3800, 84, 44, 66, 18,  0,   0,   0, F(HOLY),        0,       FS_SNUFF,  25, FS_DARK,    N,           0},
};

static const group_t G_MEADOW[] = {
    {{E_GLOOP, N, N}, 4}, {{E_GLOOP, E_GLOOP, N}, 3}, {{E_DUSKBAT, N, N}, 3}, {{E_GLOOP, E_DUSKBAT, N}, 2},
    {{E_DUSKBAT, E_DUSKBAT, N}, 1}, {{0, 0, 0}, 0},
};
static const group_t G_VALE[] = {
    {{E_GLOOP, E_GLOOP, E_GLOOP}, 2}, {{E_THORNWOLF, N, N}, 3}, {{E_SPORECAP, E_GLOOP, N}, 3},
    {{E_DUSKBAT, E_DUSKBAT, E_DUSKBAT}, 1}, {{E_THORNWOLF, E_DUSKBAT, N}, 2}, {{E_FOGWISP, N, N}, 2},
    {{E_SPORECAP, E_SPORECAP, N}, 1}, {{0, 0, 0}, 0},
};
static const group_t G_MOSS[] = {
    {{E_THORNWOLF, E_THORNWOLF, N}, 3}, {{E_SPORECAP, E_SPORECAP, E_GLOOP}, 2}, {{E_FOGWISP, E_FOGWISP, N}, 3},
    {{E_THORNWOLF, E_FOGWISP, N}, 2}, {{E_SPORECAP, E_FOGWISP, E_DUSKBAT}, 2}, {{0, 0, 0}, 0},
};
static const group_t G_COAST[] = {
    {{E_BRINEGLOOP, E_BRINEGLOOP, N}, 3}, {{E_SHORECRAB, N, N}, 3}, {{E_SEABAT, E_SEABAT, N}, 2},
    {{E_REEFHOUND, N, N}, 3}, {{E_REEFHOUND, E_SEABAT, N}, 2}, {{E_BRINEGLOOP, E_SHORECRAB, N}, 2},
    {{E_BRINEGLOOP, E_BRINEGLOOP, E_BRINEGLOOP}, 1}, {{0, 0, 0}, 0},
};
static const group_t G_TIDE[] = {
    {{E_DROWNED, E_DROWNED, N}, 3}, {{E_SERPENT, N, N}, 3}, {{E_SHORECRAB, E_SHORECRAB, N}, 2},
    {{E_DROWNED, E_SEABAT, E_SEABAT}, 2}, {{E_SERPENT, E_BRINEGLOOP, N}, 2}, {{E_REEFHOUND, E_REEFHOUND, N}, 2},
    {{0, 0, 0}, 0},
};
static const group_t G_ASH[] = {
    {{E_MAGMAGLOOP, E_MAGMAGLOOP, N}, 3}, {{E_ASHHOUND, N, N}, 3}, {{E_CINDERBAT, E_CINDERBAT, N}, 2},
    {{E_EMBERIMP, N, N}, 3}, {{E_ASHHOUND, E_CINDERBAT, N}, 2}, {{E_MAGMAGLOOP, E_EMBERIMP, N}, 2}, {{0, 0, 0}, 0},
};
static const group_t G_CINDER[] = {
    {{E_CLAYGOLEM, N, N}, 3}, {{E_EMBERIMP, E_EMBERIMP, N}, 3}, {{E_ASHHOUND, E_ASHHOUND, N}, 2},
    {{E_CLAYGOLEM, E_CINDERBAT, N}, 2}, {{E_EMBERIMP, E_CINDERBAT, E_CINDERBAT}, 2}, {{0, 0, 0}, 0},
};
static const group_t G_SPIRE[] = {
    {{E_HOLLOWGLOOP, E_HOLLOWGLOOP, N}, 2}, {{E_BONEKNIGHT, N, N}, 3}, {{E_VOIDWISP, E_VOIDWISP, N}, 2},
    {{E_HOLLOWIMP, E_HOLLOWGLOOP, N}, 2}, {{E_OBSIDIAN, N, N}, 2}, {{E_BONEKNIGHT, E_VOIDWISP, N}, 2},
    {{E_HOLLOWIMP, E_HOLLOWIMP, E_VOIDWISP}, 1}, {{0, 0, 0}, 0},
};
static const group_t *const ZONES[Z_COUNT] = {
    [Z_MEADOW] = G_MEADOW, [Z_VALE] = G_VALE, [Z_MOSS] = G_MOSS, [Z_COAST] = G_COAST,
    [Z_TIDE] = G_TIDE,     [Z_ASH] = G_ASH,   [Z_CINDER] = G_CINDER, [Z_SPIRE] = G_SPIRE,
};

const group_t *zone_group(int zone)
{
    const group_t *g = ZONES[zone < 0 || zone >= Z_COUNT ? Z_MEADOW : zone];
    int total = 0;
    for (int i = 0; g[i].weight; i++) total += g[i].weight;
    int r = rndi(total);
    for (int i = 0; g[i].weight; i++) {
        if (r < g[i].weight) return &g[i];
        r -= g[i].weight;
    }
    return &g[0];
}

int dungeon_boss(int d)
{
    static const uint8_t B[NDUNGEON] = {E_BOGMAW, E_HULK, E_DRAKE, E_KING};
    return B[d & 3];
}

/* ------------------------------------------------------------------ towns, chests */

const town_t TOWNS[NTOWN] = {
    {"HEARTH", 5, 1, {
        {"The Leaf Lamp sleeps\nin Moss Grotto, in\nthe woods northwest.",
         "Fog walls the bridge\neast. Only a lamp's\nlight burns it off.",
         "Rest at the inn: it\nkeeps your journey\ntoo (it saves)."},
        {"The east bridge is\nclear! Brinewick is\nsouth-east of it.",
         "Bolt magic cracks\nshells. Sable will\nlearn it soon.",
         "Sea folk say a lamp\nglows under the\nTide Caves."},
        {"Smoke in the north.\nEmberford stands,\nthey say. Just.",
         "You've lit two lamps!\nThe Vale is warmer\nalready.",
         "Wren's lantern was\nlit from the Leaf\nLamp, you know."},
    }},
    {"BRINEWICK", 15, 2, {
        {"The Tide Caves lie\nalong the east\nshore. Mind crabs.",
         "Fire fizzles on sea\nbeasts. Bolt bites\nthem hard.",
         "The north road ends\nin a wall of Dusk."},
        {"The Tide Caves lie\nalong the east\nshore. Mind crabs.",
         "Fire fizzles on sea\nbeasts. Bolt bites\nthem hard.",
         "The north road ends\nin a wall of Dusk."},
        {"The north road is\nopen! Emberford is\npast the ash fields.",
         "Ash beasts hate the\ncold. Frost and Hail\nwill serve you.",
         "Thank you, lamp\nbearers. The tide\nsings again."},
    }},
    {"EMBERFORD", 40, 3, {
        {"Cinder Peak smokes\nto the north-east.\nIce bites its kin.",
         "The Spire stands in\nthe great lake. The\nbridge is fogged.",
         "Our smiths make the\nbest blades west of\nthe sea."},
        {"Cinder Peak smokes\nto the north-east.\nIce bites its kin.",
         "The Spire stands in\nthe great lake. The\nbridge is fogged.",
         "Our smiths make the\nbest blades west of\nthe sea."},
        {"The Spire waits.\nHoly light wounds\nwhat lives in it.",
         "Feathers of ember\nlift the fallen.\nCarry a few.",
         "Light the way home,\nlamp bearers. We\nare counting on you."},
    }},
};

const uint8_t DUNGEON_FLOORS[NDUNGEON] = {2, 3, 3, 4};

chest_t chest_contents(int d, int f, int k)
{
    /* kind 0: item x n; kind 1: n * 10 gold; kind 2: tier-4 gear (what = hero * 2 + slot) */
    static const chest_t C[NDUNGEON][8] = {
        {{0, IT_TONIC, 3}, {1, 0, 5}, {0, IT_ANTIDOTE, 2}, {0, IT_DEW, 1}},
        {{0, IT_TONIC, 4}, {1, 0, 20}, {0, IT_FEATHER, 1}, {0, IT_DEW, 2}, {1, 0, 30}, {0, IT_TONIC, 3}},
        {{2, HERO_BRAM * 2 + EQ_WEAPON, 1}, {1, 0, 60}, {2, HERO_SABLE * 2 + EQ_WEAPON, 1}, {0, IT_DEW, 3},
         {2, HERO_WREN * 2 + EQ_WEAPON, 1}, {0, IT_FEATHER, 2}},
        {{2, HERO_BRAM * 2 + EQ_ARMOR, 1}, {0, IT_TONIC, 5}, {2, HERO_SABLE * 2 + EQ_ARMOR, 1}, {0, IT_DEW, 3},
         {2, HERO_WREN * 2 + EQ_ARMOR, 1}, {1, 0, 100}, {0, IT_FEATHER, 2}, {0, IT_DEW, 2}},
    };
    int i = f * 2 + k;
    if (d < 0 || d >= NDUNGEON || i < 0 || i >= 8) return (chest_t){1, 0, 1};
    return C[d][i];
}

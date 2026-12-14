// Night Heist: 7 handcrafted escalating isometric buildings (Suburban Home -> Obsidian Vault).
#include "levels.h"

#include <math.h>
#include <string.h>

const level_meta_t LEVEL_META[NUM_LEVELS] = {
    {"OAK ST. COTTAGE",  "GOLD WATCH",     "1 OWNER + LOCK",     400, THEME_HOME,   10, 10},
    {"MAPLESIDE HOUSE",  "RUBY BROOCH",    "2 OWNERS + LASERS",  750, THEME_HOME,   12, 12},
    {"COLLECTOR LOFT",   "JADE STATUE",    "CCTV + KEYCARD",    1200, THEME_MODERN, 13, 13},
    {"MAYOR'S MANOR",    "MAYOR SIGNET",   "3 GUARDS + 2 KEYS", 1800, THEME_MANOR,  14, 14},
    {"CLOCKWORK SUITE",  "CHRONO WATCH",   "PLATES + 3 CCTV",   2600, THEME_MODERN, 15, 15},
    {"STARLIGHT MUSEUM", "STAR SAPPHIRE",  "4 GUARDS + MATRIX", 3800, THEME_MANOR,  16, 16},
    {"OBSIDIAN VAULT",   "CROWN DIAMOND",  "MAX SECURITY!",     6000, THEME_VAULT,  16, 16},
};

static uint8_t parse_tile(char ch)
{
    switch (ch) {
    case '.': return T_VOID;
    case 'P': return T_PORCH;
    case 'E': return T_EXIT;
    case 'w': return T_WOOD;
    case 't': return T_TILE;
    case 'r': return T_RUG;
    case 's': return T_SHADOW;
    case '^': return T_PLATE;
    case '#': return T_WALL;
    case 'Y': return T_DOOR_Y;
    case 'B': return T_DOOR_B;
    default:  return T_WOOD;
    }
}

static void load_grid(const char *const *rows, int w, int h)
{
    G.mw = w;
    G.mh = h;
    for (int y = 0; y < MAP_MAX; y++)
        for (int x = 0; x < MAP_MAX; x++) {
            G.tiles[y][x] = (x < w && y < h) ? parse_tile(rows[y][x]) : T_VOID;
            G.seen[y][x] = 0;
            if (x < w && y < h && G.tiles[y][x] == T_EXIT) {
                G.exit_x = x + 0.5f;
                G.exit_y = y + 0.5f;
            }
        }
}

static void add_prop(int gx, int gy, prop_kind_t kind, loot_kind_t loot,
                     uint16_t val, uint8_t group, const char *label)
{
    if (G.nprops >= MAX_PROPS) return;
    prop_t *p = &G.props[G.nprops++];
    memset(p, 0, sizeof(*p));
    p->gx = (uint8_t)gx;
    p->gy = (uint8_t)gy;
    p->kind = (uint8_t)kind;
    p->loot = (uint8_t)loot;
    p->value = val;
    p->group = group;
    p->label = label;
    if (loot == LK_CASH) G.loot_total++;
}

static void add_guard(guard_kind_t kind, float spd, float range, float half_ang,
                      int nwp, const float *wx, const float *wy)
{
    if (G.nguards >= MAX_GUARDS || nwp < 2) return;
    guard_t *g = &G.guards[G.nguards++];
    memset(g, 0, sizeof(*g));
    g->kind = (uint8_t)kind;
    g->spd = spd;
    g->range = range;
    g->half_ang = half_ang;
    g->nwp = (uint8_t)(nwp > 4 ? 4 : nwp);
    for (int i = 0; i < g->nwp; i++) {
        g->wx[i] = wx[i];
        g->wy[i] = wy[i];
    }
    g->x = wx[0];
    g->y = wy[0];
    g->wp_i = 1;
    g->dir = atan2f(wy[1] - wy[0], wx[1] - wx[0]);
}

static void add_cam(float x, float y, float base_a, float sweep_a, float spd, float range, uint8_t group)
{
    if (G.ncams >= MAX_CAMS) return;
    cam_t *c = &G.cams[G.ncams++];
    memset(c, 0, sizeof(*c));
    c->x = x;
    c->y = y;
    c->base_a = base_a;
    c->sweep_a = sweep_a;
    c->spd = spd;
    c->range = range;
    c->cur_a = base_a;
    c->group = group;
}

static void add_laser(float x0, float y0, float x1, float y1, float period, float phase, uint8_t group)
{
    if (G.nlasers >= MAX_LASERS) return;
    laser_t *l = &G.lasers[G.nlasers++];
    memset(l, 0, sizeof(*l));
    l->x0 = x0;
    l->y0 = y0;
    l->x1 = x1;
    l->y1 = y1;
    l->period = period;
    l->phase = phase;
    l->group = group;
    l->active = 1;
}

void levels_load(int lvl)
{
    if (lvl < 0) lvl = 0;
    if (lvl >= NUM_LEVELS) lvl = NUM_LEVELS - 1;
    G.level = lvl;
    G.theme = (theme_t)LEVEL_META[lvl].theme;
    G.nprops = 0;
    G.nguards = 0;
    G.ncams = 0;
    G.nlasers = 0;
    G.loot_count = 0;
    G.loot_total = 0;
    memset(G.switch_off, 0, sizeof(G.switch_off));

    switch (lvl) {
    case 0: { /* 1. OAK ST. COTTAGE (10x10) — Simple starter suburban bungalow */
        static const char *const MAP[10] = {
            "##########",
            "#www#tttt#",
            "#www#tttt#",
            "#wwwYtttt#",
            "######t###",
            "#srrrrrrr#",
            "#rwwwwwwr#",
            "#rwwwwwsr#",
            "#E########",
            "PP........",
        };
        load_grid(MAP, 10, 10);
        G.px = 1.5f; G.py = 7.4f; G.pdir = -1.57f;

        /* Bedroom (locked behind Brass Door Y at 4,3) */
        add_prop(1, 1, PR_BED,       LK_NONE,   0,   0, NULL);
        add_prop(3, 1, PR_SAFE,      LK_TARGET, 400, 0, "GOLD WATCH");
        add_prop(1, 3, PR_DRESSER,   LK_CASH,   140, 0, "GOLD RING");
        /* Kitchen (northeast) */
        add_prop(8, 1, PR_DESK,      LK_KEY_Y,  0,   0, "BRASS KEY");
        add_prop(5, 1, PR_DRESSER,   LK_CASH,   120, 0, "SILVER CUP");
        /* Living room (south) */
        add_prop(3, 7, PR_DRESSER,   LK_CASH,   100, 0, "PEARL PIN");
        add_prop(8, 6, PR_BOOKSHELF, LK_EMPTY,  0,   0, "OLD BOOKS");
        add_prop(4, 6, PR_PLANT,     LK_NONE,   0,   0, NULL);

        const float gx[] = {2.5f, 7.5f};
        const float gy[] = {5.5f, 5.5f};
        add_guard(GK_OWNER, 1.05f, 2.8f, 0.42f, 2, gx, gy);
        break;
    }

    case 1: { /* 2. MAPLESIDE HOUSE (12x12) — Larger family house + first breaker & laser puzzle */
        static const char *const MAP[12] = {
            "############",
            "#rrrr#ttttt#",
            "#rrrr#ttttt#",
            "#rrrrYttttt#",
            "#########tt#",
            "#swwwwwswwt#",
            "#wwwrrrrrrt#",
            "#www#www#wt#",
            "#www#sww#wt#",
            "#www#wwwwww#",
            "#E##########",
            "PP..........",
        };
        load_grid(MAP, 12, 12);
        G.px = 1.5f; G.py = 9.4f; G.pdir = -1.57f;

        /* Master suite (NW, locked by Y at 5,3) */
        add_prop(1, 1, PR_SAFE,      LK_TARGET, 750, 0, "RUBY BROOCH");
        add_prop(4, 1, PR_BED,       LK_NONE,   0,   0, NULL);
        add_prop(1, 3, PR_DRESSER,   LK_CASH,   180, 0, "GOLD LOCKET");
        /* Dining / Kitchen (NE, guarded by Switch-1 Laser across 9..10,4) */
        add_prop(10, 1, PR_DRESSER,  LK_CASH,   200, 0, "SILVER TRAY");
        add_prop(6, 1, PR_BOOKSHELF, LK_EMPTY,  0,   0, "COOKBOOKS");
        /* Center Study (key + laser breaker) */
        add_prop(7, 8, PR_DESK,      LK_KEY_Y,  0,   0, "BRASS KEY");
        add_prop(5, 7, PR_SWITCH,    LK_NONE,   0,   1, "LASER OFF");
        /* West Den & Hall */
        add_prop(1, 7, PR_DRESSER,   LK_CASH,   150, 0, "COINS");
        add_prop(3, 8, PR_PLANT,     LK_NONE,   0,   0, NULL);
        add_prop(9, 8, PR_DESK,      LK_CASH,   170, 0, "SILK PURSE");

        const float g1x[] = {2.5f, 9.5f};
        const float g1y[] = {6.5f, 6.5f};
        add_guard(GK_OWNER, 1.25f, 3.0f, 0.45f, 2, g1x, g1y);
        const float g2x[] = {6.5f, 10.2f};
        const float g2y[] = {2.5f, 2.5f};
        add_guard(GK_GUARD, 1.35f, 3.1f, 0.46f, 2, g2x, g2y);

        add_laser(9.0f, 4.5f, 11.0f, 4.5f, 0.0f, 0.0f, 1);   /* cut by Switch #1 */
        add_laser(4.5f, 5.0f, 4.5f, 7.0f, 3.4f, 0.0f, 0);    /* timed hallway pulse */
        break;
    }

    case 2: { /* 3. COLLECTOR'S LOFT (13x13) — Modern smart apartment with CCTV + Keycard */
        static const char *const MAP[13] = {
            "#############",
            "#tttt#rrrrrr#",
            "#ttttBrrrrrr#",
            "#tttt#rrrrrr#",
            "######rr#####",
            "#swwwwrrwwws#",
            "#wwwwrrrrwww#",
            "#ww#rrrr#www#",
            "#ww#wwww#www#",
            "#ww#wwww#sww#",
            "#wwwwwwswwww#",
            "######E######",
            ".....PPP.....",
        };
        load_grid(MAP, 13, 13);
        G.px = 6.5f; G.py = 10.4f; G.pdir = -1.57f;

        /* Glass Vault Closet (NW, locked by Blue Keycard B at 5,2) */
        add_prop(2, 2, PR_PEDESTAL,  LK_TARGET, 1200, 0, "JADE STATUE");
        add_prop(1, 1, PR_SAFE,      LK_CASH,   320,  0, "GOLD BARS");
        /* West Lounge (Breaker #1 kills Gallery Laser & CCTV #1) */
        add_prop(1, 6, PR_SWITCH,    LK_NONE,   0,    1, "SEC-1 OFF");
        add_prop(1, 9, PR_DRESSER,   LK_CASH,   220,  0, "ART PRINT");
        /* East Smart Office (Blue Keycard!) */
        add_prop(11, 5, PR_DESK,     LK_KEY_B,  0,    0, "BLUE KEYCARD");
        add_prop(11, 8, PR_BOOKSHELF,LK_CASH,   260,  0, "RARE COINS");
        /* North Gallery & Center Cover */
        add_prop(11, 1, PR_DRESSER,  LK_CASH,   280,  0, "OPAL RING");
        add_prop(5, 8, PR_PLANT,     LK_NONE,   0,    0, NULL);
        add_prop(7, 8, PR_PLANT,     LK_NONE,   0,    0, NULL);

        const float g1x[] = {6.5f, 10.5f};
        const float g1y[] = {2.5f, 2.5f};
        add_guard(GK_GUARD, 1.45f, 3.3f, 0.48f, 2, g1x, g1y);
        const float g2x[] = {2.5f, 10.5f};
        const float g2y[] = {10.5f, 10.5f};
        add_guard(GK_GUARD, 1.35f, 3.1f, 0.45f, 2, g2x, g2y);

        add_cam(6.5f, 5.1f, 1.57f, 0.85f, 1.1f, 3.6f, 1);
        add_cam(11.5f, 9.8f, -2.2f, 0.70f, 1.2f, 3.4f, 0);
        add_laser(6.0f, 4.5f, 8.0f, 4.5f, 0.0f, 0.0f, 1);    /* cut by Switch #1 */
        break;
    }

    case 3: { /* 4. MAYOR'S MANOR (14x14) — Dual-key estate with 3 guards, 2 CCTV, 2 lasers */
        static const char *const MAP[14] = {
            "##############",
            "#rrrr#ttttttt#",
            "#rrrrBttttttt#",
            "#rrrr#ttttttt#",
            "######tt######",
            "#wwwwrtttrwww#",
            "#swwwrtstrwww#",
            "#wwwwr###rwww#",
            "###w#rrrrr#Y##",
            "#www#rwwwr#tt#",
            "#www#rwwwr#tt#",
            "#swwwrrrrr#tt#",
            "######E#######",
            ".....PPP......",
        };
        load_grid(MAP, 14, 14);
        G.px = 6.5f; G.py = 11.4f; G.pdir = -1.57f;

        /* Mayor's Master Study (NW, locked by Blue Keycard B at 5,2) */
        add_prop(2, 2, PR_PEDESTAL,  LK_TARGET, 1800, 0, "MAYOR SIGNET");
        add_prop(1, 1, PR_SAFE,      LK_CASH,   400,  0, "BOND DEEDS");
        /* West Library (Brass Key + Breaker #1) */
        add_prop(1, 9, PR_BOOKSHELF, LK_KEY_Y,  0,    0, "BRASS KEY");
        add_prop(1, 5, PR_SWITCH,    LK_NONE,   0,    1, "GALLERY OFF");
        add_prop(2, 11, PR_DRESSER,  LK_CASH,   280,  0, "GOLD CHALICE");
        /* East Banquet Vault (behind Brass Door Y at 11,8 -> holds Blue Keycard!) */
        add_prop(12, 11, PR_SAFE,    LK_KEY_B,  0,    0, "BLUE KEYCARD");
        add_prop(12, 9, PR_DRESSER,  LK_CASH,   340,  0, "SILVERWARE");
        /* North Gallery & Hallway Props */
        add_prop(12, 1, PR_DESK,     LK_CASH,   360,  0, "EMERALD PIN");
        add_prop(12, 5, PR_DRESSER,  LK_EMPTY,  0,    0, "TAX FORMS");
        add_prop(7, 10, PR_PLANT,    LK_NONE,   0,    0, NULL);

        const float g1x[] = {5.5f, 9.5f, 9.5f, 5.5f};
        const float g1y[] = {8.5f, 8.5f, 11.5f, 11.5f};
        add_guard(GK_GUARD, 1.45f, 3.2f, 0.46f, 4, g1x, g1y);
        const float g2x[] = {2.5f, 4.5f};
        const float g2y[] = {6.5f, 6.5f};
        add_guard(GK_GUARD, 1.35f, 3.1f, 0.46f, 2, g2x, g2y);
        const float g3x[] = {6.5f, 11.5f};
        const float g3y[] = {2.5f, 2.5f};
        add_guard(GK_ELITE, 1.60f, 3.5f, 0.50f, 2, g3x, g3y);

        add_cam(6.5f, 5.1f, 1.57f, 0.80f, 1.15f, 3.5f, 1);
        add_cam(12.2f, 3.5f, -2.5f, 0.70f, 1.30f, 3.8f, 0);
        add_laser(6.0f, 4.5f, 8.0f, 4.5f, 0.0f, 0.0f, 1);    /* cut by Switch #1 */
        add_laser(10.5f, 5.0f, 10.5f, 7.0f, 3.0f, 1.0f, 0);  /* timed east hall laser */
        break;
    }

    case 4: { /* 5. CLOCKWORK SUITE (15x15) — High-tech penthouse with pressure alarms + dual switches */
        static const char *const MAP[15] = {
            "###############",
            "#ttttt#rrrrrrr#",
            "#tttttBrrrrrrr#",
            "#ttttt#rrrrrrr#",
            "#######rr######",
            "#wwws#rrrr#sww#",
            "#wwwwYrr^r#www#",
            "#wwww#r##r#www#",
            "######rrrr###w#",
            "#ww#swwwwwws#w#",
            "#ww#www^^www#w#",
            "#wwwwwwwwwwwww#",
            "#swwwrrrrrwwws#",
            "#######E#######",
            "......PPP......",
        };
        load_grid(MAP, 15, 15);
        G.px = 7.5f; G.py = 12.4f; G.pdir = -1.57f;

        /* Armored Safe Suite (NW, behind Blue Keycard B at 6,2) */
        add_prop(2, 1, PR_SAFE,      LK_TARGET, 2600, 0, "CHRONO WATCH");
        add_prop(1, 3, PR_PEDESTAL,  LK_CASH,   480,  0, "PLATINUM BAR");
        /* East Server Wing (Brass Key + Switch #1 disables Pressure Plates & Laser #1) */
        add_prop(13, 5, PR_DESK,     LK_KEY_Y,  0,    0, "BRASS KEY");
        add_prop(12, 6, PR_SWITCH,   LK_NONE,   0,    1, "PLATES OFF");
        add_prop(11, 7, PR_DRESSER,  LK_CASH,   380,  0, "CRYPTO KEY");
        /* West Executive Office (behind Brass Door Y at 5,6 -> Blue Keycard + Switch #2) */
        add_prop(1, 5, PR_DESK,      LK_KEY_B,  0,    0, "BLUE KEYCARD");
        add_prop(1, 7, PR_SWITCH,    LK_NONE,   0,    2, "CCTV-2 OFF");
        add_prop(3, 5, PR_BOOKSHELF, LK_CASH,   350,  0, "GOLD COMPASS");
        /* North Sky-Lounge */
        add_prop(13, 1, PR_DRESSER,  LK_CASH,   420,  0, "DIAMOND CUFF");
        add_prop(4, 11, PR_PLANT,    LK_NONE,   0,    0, NULL);
        add_prop(10, 11, PR_PLANT,   LK_NONE,   0,    0, NULL);

        const float g1x[] = {2.5f, 12.5f};
        const float g1y[] = {11.5f, 11.5f};
        add_guard(GK_GUARD, 1.60f, 3.4f, 0.48f, 2, g1x, g1y);
        const float g2x[] = {6.5f, 9.5f, 9.5f, 6.5f};
        const float g2y[] = {5.5f, 5.5f, 8.5f, 8.5f};
        add_guard(GK_GUARD, 1.50f, 3.2f, 0.46f, 4, g2x, g2y);
        const float g3x[] = {7.5f, 12.5f};
        const float g3y[] = {2.5f, 2.5f};
        add_guard(GK_ELITE, 1.75f, 3.6f, 0.52f, 2, g3x, g3y);

        add_cam(7.5f, 9.1f, 1.57f, 0.90f, 1.25f, 3.6f, 1);
        add_cam(12.5f, 1.2f, 2.35f, 0.80f, 1.35f, 4.0f, 2);
        add_cam(2.5f, 12.6f, -1.0f, 0.65f, 1.10f, 3.2f, 0);
        add_laser(7.0f, 4.5f, 9.0f, 4.5f, 0.0f, 0.0f, 1);    /* cut by Switch #1 */
        add_laser(9.5f, 1.0f, 9.5f, 4.0f, 0.0f, 0.0f, 2);    /* cut by Switch #2 */
        add_laser(1.0f, 9.5f, 3.0f, 9.5f, 2.8f, 0.4f, 0);    /* timed west corridor */
        break;
    }

    case 5: { /* 6. STARLIGHT MUSEUM (16x16) — Multi-wing heist puzzle (2 keys + 2 breakers + 4 guards) */
        static const char *const MAP[16] = {
            "################",
            "#tttt#rrrr#tttt#",
            "#ttttYrrrrBtttt#",
            "#tttt#rrrr#tttt#",
            "######rrrr######",
            "#swww#rr^r#wwws#",
            "#wwww#rrrr#wwww#",
            "#wwww#r##r#wwww#",
            "#ww###rrrr###ww#",
            "#ww#swwwwwws#ww#",
            "#ww#www^^www#ww#",
            "#ww#wwwwwwww#ww#",
            "#wwwwwwwwwwwwww#",
            "#swwwwrrrrwwwws#",
            "#######E########",
            "......PPP.......",
        };
        load_grid(MAP, 16, 16);
        G.px = 7.5f; G.py = 13.4f; G.pdir = -1.57f;

        /* NE Jewel Sanctum (locked by Blue Keycard B at 10,2 -> Target Pedestal!) */
        add_prop(13, 2, PR_PEDESTAL, LK_TARGET, 3800, 0, "STAR SAPPHIRE");
        add_prop(14, 1, PR_SAFE,     LK_CASH,   650,  0, "ROYAL TIARA");
        /* NW Security Archive (locked by Brass Key Y at 5,2 -> Blue Keycard + Switch #1!) */
        add_prop(1, 1, PR_DESK,      LK_KEY_B,  0,    0, "BLUE KEYCARD");
        add_prop(4, 1, PR_SWITCH,    LK_NONE,   0,    1, "ATRIUM OFF");
        add_prop(1, 3, PR_PEDESTAL,  LK_CASH,   520,  0, "GOLD MASK");
        /* East Relic Wing (Brass Key!) */
        add_prop(14, 5, PR_DESK,     LK_KEY_Y,  0,    0, "BRASS KEY");
        add_prop(14, 7, PR_PEDESTAL, LK_CASH,   480,  0, "JADE AMULET");
        /* West Relic Wing (Switch #2 cuts Sanctum Laser!) */
        add_prop(1, 5, PR_SWITCH,    LK_NONE,   0,    2, "SANCTUM OFF");
        add_prop(1, 7, PR_PEDESTAL,  LK_CASH,   460,  0, "RUBY CHALICE");
        /* Rotunda cover pillars */
        add_prop(5, 11, PR_PLANT,    LK_NONE,   0,    0, NULL);
        add_prop(10, 11, PR_PLANT,   LK_NONE,   0,    0, NULL);

        const float g1x[] = {2.5f, 13.5f};
        const float g1y[] = {12.5f, 12.5f};
        add_guard(GK_GUARD, 1.65f, 3.5f, 0.48f, 2, g1x, g1y);
        const float g2x[] = {6.5f, 9.5f, 9.5f, 6.5f};
        const float g2y[] = {4.5f, 4.5f, 8.5f, 8.5f};
        add_guard(GK_ELITE, 1.70f, 3.6f, 0.50f, 4, g2x, g2y);
        const float g3x[] = {1.5f, 4.5f};
        const float g3y[] = {6.5f, 6.5f};
        add_guard(GK_GUARD, 1.50f, 3.2f, 0.46f, 2, g3x, g3y);
        const float g4x[] = {11.5f, 14.5f};
        const float g4y[] = {6.5f, 6.5f};
        add_guard(GK_GUARD, 1.50f, 3.2f, 0.46f, 2, g4x, g4y);

        add_cam(7.5f, 1.2f, 1.57f, 0.90f, 1.35f, 4.0f, 1);
        add_cam(14.5f, 9.5f, -2.1f, 0.70f, 1.25f, 3.5f, 0);
        add_cam(1.5f, 9.5f, -1.0f, 0.70f, 1.25f, 3.5f, 0);
        add_laser(6.0f, 4.5f, 10.0f, 4.5f, 3.0f, 0.0f, 1);   /* pulsing atrium beam */
        add_laser(11.5f, 1.0f, 11.5f, 4.0f, 0.0f, 0.0f, 2);  /* sanctum guard beam (Switch #2) */
        add_laser(1.0f, 9.5f, 3.0f, 9.5f, 2.8f, 0.5f, 0);
        add_laser(13.0f, 9.5f, 15.0f, 9.5f, 2.8f, 1.6f, 0);
        break;
    }

    default: { /* 7. OBSIDIAN VAULT (16x16) — Master heist finale! */
        static const char *const MAP[16] = {
            "################",
            "#tttt#rrrr#tttt#",
            "#tttt#rrrr#tttt#",
            "#tttt#rrrr#tttt#",
            "##Y#####B####tt#",
            "#swwt#tt^t#ttws#",
            "#wwww#tttt#wwww#",
            "#wwww#t##t#wwww#",
            "#ww###tttt###ww#",
            "#ww#swwwwwws#ww#",
            "#ww#ttt^^ttt#ww#",
            "#ww#tttttttt#ww#",
            "#tttttttttttttt#",
            "#sttttrrrrtttts#",
            "#######E########",
            "......PPP.......",
        };
        load_grid(MAP, 16, 16);
        G.px = 7.5f; G.py = 13.4f; G.pdir = -1.57f;

        /* Inner Diamond Vault (North Center, behind Blue Keycard B at 8,4) */
        add_prop(7, 2, PR_PEDESTAL,  LK_TARGET, 6000, 0, "CROWN DIAMOND");
        add_prop(6, 1, PR_SAFE,      LK_CASH,   800,  0, "GOLD BULLION");
        add_prop(9, 1, PR_SAFE,      LK_CASH,   800,  0, "BEARER BONDS");
        /* NE Vault Control Room (open from East Wing -> Brass Key + Switch #1) */
        add_prop(14, 1, PR_DESK,     LK_KEY_Y,  0,    0, "BRASS KEY");
        add_prop(11, 2, PR_SWITCH,   LK_NONE,   0,    1, "WEST SEC OFF");
        add_prop(11, 3, PR_SAFE,     LK_CASH,   600,  0, "SAPPHIRE BOX");
        /* NW Vault Annex (behind Brass Door Y at 2,4 -> Blue Keycard + Switch #2) */
        add_prop(1, 1, PR_SAFE,      LK_KEY_B,  0,    0, "BLUE KEYCARD");
        add_prop(4, 2, PR_SWITCH,    LK_NONE,   0,    2, "VAULT SEC OFF");
        add_prop(1, 3, PR_SAFE,      LK_CASH,   650,  0, "PLATINUM DISK");
        /* Lobby cover pillars */
        add_prop(5, 11, PR_PLANT,    LK_NONE,   0,    0, NULL);
        add_prop(10, 11, PR_PLANT,   LK_NONE,   0,    0, NULL);

        const float g1x[] = {2.5f, 13.5f};
        const float g1y[] = {12.5f, 12.5f};
        add_guard(GK_ELITE, 1.80f, 3.7f, 0.50f, 2, g1x, g1y);
        const float g2x[] = {6.5f, 9.5f, 9.5f, 6.5f};
        const float g2y[] = {5.5f, 5.5f, 8.5f, 8.5f};
        add_guard(GK_ELITE, 1.75f, 3.6f, 0.50f, 4, g2x, g2y);
        const float g3x[] = {1.5f, 4.5f};
        const float g3y[] = {6.5f, 6.5f};
        add_guard(GK_GUARD, 1.65f, 3.4f, 0.48f, 2, g3x, g3y);
        const float g4x[] = {11.5f, 14.5f};
        const float g4y[] = {6.5f, 6.5f};
        add_guard(GK_ELITE, 1.75f, 3.6f, 0.50f, 2, g4x, g4y);

        add_cam(7.5f, 1.1f, 1.57f, 0.95f, 1.45f, 4.0f, 2);
        add_cam(12.5f, 1.2f, 2.10f, 0.85f, 1.35f, 3.8f, 0);
        add_cam(2.5f, 5.2f, 1.57f, 0.80f, 1.30f, 3.6f, 1);
        add_cam(7.5f, 9.1f, 1.57f, 0.90f, 1.40f, 3.8f, 1);

        add_laser(6.0f, 3.5f, 10.0f, 3.5f, 0.0f, 0.0f, 2);   /* Inner vault beam (Switch #2) */
        add_laser(1.0f, 5.5f, 5.0f, 5.5f, 0.0f, 0.0f, 1);    /* West door guard (Switch #1) */
        add_laser(13.0f, 4.5f, 15.0f, 4.5f, 2.6f, 0.0f, 0);  /* Timed NE control door */
        add_laser(1.0f, 9.5f, 3.0f, 9.5f, 2.6f, 0.8f, 0);
        add_laser(13.0f, 9.5f, 15.0f, 9.5f, 2.6f, 1.7f, 0);
        break;
    }
    }
}

bool level_tile_solid(int gx, int gy)
{
    if (gx < 0 || gy < 0 || gx >= G.mw || gy >= G.mh) return true;
    uint8_t t = G.tiles[gy][gx];
    if (t == T_VOID || t == T_WALL) return true;
    if (t == T_DOOR_Y && !G.has_key_y) return true;
    if (t == T_DOOR_B && !G.has_key_b) return true;
    /* Solid furniture footprints */
    for (int i = 0; i < G.nprops; i++) {
        const prop_t *p = &G.props[i];
        if (p->gx == gx && p->gy == gy) {
            if (p->kind == PR_SWITCH) return false; /* wall-mounted breaker: step right up to it */
            return true;
        }
    }
    return false;
}

bool level_tile_opaque(int gx, int gy)
{
    if (gx < 0 || gy < 0 || gx >= G.mw || gy >= G.mh) return true;
    uint8_t t = G.tiles[gy][gx];
    if (t == T_WALL || t == T_DOOR_Y || t == T_DOOR_B) return true;
    for (int i = 0; i < G.nprops; i++) {
        const prop_t *p = &G.props[i];
        if (p->gx == gx && p->gy == gy &&
            (p->kind == PR_BOOKSHELF || p->kind == PR_PLANT || p->kind == PR_SAFE)) {
            return true;
        }
    }
    return false;
}

bool level_los(float x0, float y0, float x1, float y1)
{
    float dx = x1 - x0, dy = y1 - y0;
    float d = sqrtf(dx * dx + dy * dy);
    int steps = (int)(d * 5.0f) + 1;
    if (steps < 2) return true;
    for (int i = 1; i < steps; i++) {
        float u = (float)i / (float)steps;
        int gx = (int)floorf(x0 + dx * u);
        int gy = (int)floorf(y0 + dy * u);
        if (level_tile_opaque(gx, gy)) return false;
    }
    return true;
}

void level_grid_to_iso(float gx, float gy, float *sx, float *sy)
{
    *sx = (gx - gy) * (float)ISO_HW;
    *sy = (gx + gy) * (float)ISO_HH;
}

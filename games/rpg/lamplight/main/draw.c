// Lamplight's screens: the field (the Vale or a dungeon floor), towns, the battle (battle.c draws
// it), the PWR menu and its pages, the title, the ending, the text box, banners, the rim marker
// toward the next goal, and the iris between scenes.
#include <stdio.h>
#include "game_int.h"
#include "help.h"

bool game_goal(int *gx, int *gy);
int game_field_spells(uint8_t *out);
bool game_has_save(void);

static struct {
    int cam_x, cam_y;      /* world pixel at the screen's centre */
    uint8_t ring[NSEG];
    bool blink;
    int frame;             /* tile animation frame */
    int my;                /* the menu's slide: negative while it comes down */
} D;

/* ------------------------------------------------------------------ widgets */

void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge)
{
    if (y >= B->y1 || y + h <= B->y0) return;
    for (int r = gfx_maxi(0, B->y0 - y); r < h && y + r < B->y1; r++) {
        bool e = r == 0 || r == h - 1;
        int in = e ? 1 : 0;   /* round the corners off by a pixel */
        hspan(B, y + r, x + in, x + w - in, e ? edge : fill);
        if (!e) {
            pset(B, x, y + r, edge);
            pset(B, x + w - 1, y + r, edge);
        }
    }
}

void draw_panel(const band_t *B, int x, int y, int w, int h) { draw_box(B, x, y, w, h, P_PANEL, P_PANEL_EDGE); }

void draw_bar(const band_t *B, int x, int y, int w, int h, float f, uint8_t c, uint8_t bg)
{
    int n = (int)(clampf(f, 0, 1) * w + 0.5f);
    fill_rect(B, x, y, w, h, bg);
    fill_rect(B, x, y, n, h, c);
}

void draw_big(const band_t *B, int row, const char *t, uint8_t tc, const char *v, uint8_t vc)
{
    int y = BIG_Y0 + row * BIG_DY + D.my, x = LC - BIG_BW / 2;
    if (y + BIG_BH <= B->y0 || y >= B->y1) return;
    draw_box(B, x, y, BIG_BW, BIG_BH, P_PANEL, P_PANEL_HI);
    if (v) {
        draw_text(B, t, x + 5, y + 4, tc, 1);
        draw_text(B, v, x + BIG_BW - 5 - text_width(v, 1), y + 4, vc, 1);
    } else {
        draw_text(B, t, LC - text_width(t, 1) / 2, y + 4, tc, 1);
    }
}

/* a grid cell; the label sits at the top (a second line may go under it) or, with on, in the middle */
void draw_grid(const band_t *B, int i, const char *t, uint8_t tc, bool mid)
{
    int x = GRID_X0 + (i & 1) * (GRID_BW + 2), y = GRID_Y0 + (i / 2) * GRID_DY + D.my;
    if (y + GRID_BH <= B->y0 || y >= B->y1) return;
    draw_box(B, x, y, GRID_BW, GRID_BH, P_PANEL_HI, P_PANEL_EDGE);
    draw_text(B, t, x + GRID_BW / 2 - text_width(t, 1) / 2, y + (mid ? 7 : 3), tc, 1);
}

static void label(const band_t *B, const char *t, int y, uint8_t c) { draw_label(B, t, y + D.my, c, 1); }

/* ------------------------------------------------------------------ the field */

static int walk_frame(void)
{
    if (W.mv >= 1) return 0;
    return W.mv < 0.5f ? 1 + (W.step_frame & 1) : 0;
}

static void tile_row(const band_t *B, int y)
{
    int wy = D.cam_y - LC + y;
    int ty = wy >> 4, ry = wy & 15;
    uint8_t *row = gfx_row(B, y);
    int xa = gfx_xa[y], xb = gfx_xb[y];
    int x = xa;
    while (x < xb) {
        int wx = D.cam_x - LC + x;
        int tx = wx >> 4, rx = wx & 15;
        int n = gfx_mini(16 - rx, xb - x);
        int t = map_tile(W.map, tx, ty);
        int f = 0;
        if (t == T_SEA || t == T_DUSK1 || t == T_DUSK2 || t == T_DUSK3 || t == T_ASH || t == T_ALTAR_LIT || t == T_SPRING) f = D.frame;
        if (t == T_WALL) f = map_tile(W.map, tx, ty + 1) != T_WALL ? 1 : 0;   /* a wall's face shows above floor */
        const uint8_t *src = art_tile[t][f] + ry * 16 + rx;
        memcpy(row + x, src, (size_t)n);
        if (t == T_SEA && W.map == 0) {   /* foam where the sea meets land */
            bool up = ry < 2 && map_tile(0, tx, ty - 1) != T_SEA;
            bool dn = ry > 13 && map_tile(0, tx, ty + 1) != T_SEA;
            bool lf = map_tile(0, tx - 1, ty) != T_SEA, rt = map_tile(0, tx + 1, ty) != T_SEA;
            for (int k = 0; k < n; k++) {
                int px = rx + k;
                if (up || dn || (lf && px < 2) || (rt && px > 13)) row[x + k] = (px + ry + D.frame) & 1 ? P_WATER_HI : P_ICE_HI;
            }
        }
        x += n;
    }
}

static void draw_field(const band_t *B)
{
    for (int y = B->y0; y < B->y1; y++) tile_row(B, y);
    /* remote Bluetooth companion (P2) on the same map & floor */
    if (mp_peer_same_map()) {
        int wx, wy;
        mp_peer_world_xy(&wx, &wy);
        int psx = LC + (wx - D.cam_x) - 8, psy = LC + (wy - D.cam_y) - 10;
        if (psy + 20 >= B->y0 && psy - 12 < B->y1) {
            int pd = W.mp.dir == DIR_DOWN ? 0 : W.mp.dir == DIR_UP ? 1 : 2;
            int pf = mp_peer_walk_frame();
            fill_rect(B, psx + 3, psy + 15, 10, 2, P_SHADOW);
            /* soft cyan halo + companion sprite */
            ring_circle(B, psx + 8, psy + 11, 8, W.mp.in_battle && D.blink ? P_GOLD_HI : P_TEAL_HI);
            blit_img(B, art_walk[pd][pf], 16, 16, psx, psy, 1, W.mp.dir == DIR_LEFT);
            if (W.mp.wave_t > 0) {
                int wr = 10 + (int)((1.6f - W.mp.wave_t) * 14);
                ring_circle(B, psx + 8, psy + 8, wr, P_GOLD_HI);
            }
            const char *tag = W.mp.in_battle ? (D.blink ? "P2!" : "P2") : "P2";
            int tw = text_width(tag, 1);
            draw_text(B, tag, psx + 8 - tw / 2 + 1, psy - 8, P_INK, 1);
            draw_text(B, tag, psx + 8 - tw / 2, psy - 9, W.mp.in_battle ? P_GOLD_HI : P_TEAL_HI, 1);
        }
    }
    /* the leader, standing on the tile below the centre's middle */
    int d = W.dir == DIR_DOWN ? 0 : W.dir == DIR_UP ? 1 : 2;
    const uint8_t *img = art_walk[d][walk_frame()];
    int sx = LC - 8, sy = LC - 10;
    fill_rect(B, sx + 3, sy + 15, 10, 2, P_SHADOW);
    blit_img(B, img, 16, 16, sx, sy, 1, W.dir == DIR_LEFT);
    if (W.mp.my_wave_t > 0) {
        int wr = 10 + (int)((1.4f - W.mp.my_wave_t) * 14);
        ring_circle(B, LC, LC, wr, P_GOLD_HI);
    }
}

static void draw_field_hud(const band_t *B)
{
    /* little HP bars while anyone is hurt */
    bool hurt = false;
    for (int h = 0; h < NHERO; h++) hurt |= W.hero[h].hp < hero_max(h, ST_HP) || W.hero[h].poison;
    if (hurt && B->y1 > 136 && B->y0 < 142) {
        for (int h = 0; h < NHERO; h++) {
            int x = LC - 32 + h * 22;
            float r = (float)W.hero[h].hp / hero_max(h, ST_HP);
            fill_rect(B, x - 1, 136, 22, 6, P_INK);
            draw_bar(B, x, 137, 20, 2, r, W.hero[h].poison ? P_PURP_HI : r < 0.25f ? P_HP_LOW : P_HP, P_DGREY);
            draw_bar(B, x, 140, 20, 1, (float)W.hero[h].mp / gfx_maxi(1, hero_max(h, ST_MP)), P_MP, P_DGREY);
        }
    }
    if (W.mp.linked && !W.msg_n && B->y0 < 24) {
        char p[24];
        mp_peer_place(p, sizeof(p));
        draw_label(B, p, 14, W.mp.in_battle && D.blink ? P_GOLD_HI : P_TEAL_HI, 1);
    }
}

/* ------------------------------------------------------------------ towns */

typedef struct { uint8_t sky0, sky1, roof, wall, ground; } town_look_t;
static const town_look_t TOWN_LOOK[NTOWN] = {
    {P_WATER_HI, P_ICE_HI, P_RED, P_BONE, P_GRASS},
    {P_WATER, P_WATER_HI, P_TEAL_DK, P_SAND_HI, P_SAND},
    {P_FIRE_DK, P_RED_DK, P_STONE_DK, P_STONE_HI, P_DGREY},
};

static void draw_town_scene(const band_t *B)
{
    const town_look_t *L = &TOWN_LOOK[W.town % NTOWN];
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            uint8_t c = y < 126 ? (((x + y) & 3) < (y * 4 / 126) ? L->sky1 : L->sky0) : L->ground;
            row[x] = c;
        }
    }
    /* a row of houses along the bottom */
    for (int i = 0; i < 6; i++) {
        int hx = 14 + i * 22, hw = 18, hy = 108 + (i % 3) * 3;
        fill_rect(B, hx, hy, hw, 126 - hy, L->wall);
        for (int k = 0; k < 8; k++) hspan(B, hy - 8 + k, hx + 8 - k - 1, hx + hw - 8 + k + 1, L->roof);
        fill_rect(B, hx + 3, hy + 5, 4, 4, (i + W.town) % 2 ? P_GOLD_HI : P_INK);
        fill_rect(B, hx + 11, hy + 8, 4, 126 - hy - 8, P_WOOD_DK);
    }
    /* the town's lamp post, lit */
    fill_rect(B, LC - 1, 112, 2, 16, P_INK);
    fill_circle(B, LC, 109, 4 + (D.blink ? 1 : 0), P_GOLD_HI);
    fill_circle(B, LC, 109, 2, P_WHITE);
}

static void draw_town(const band_t *B)
{
    const town_t *T = &TOWNS[W.town];
    draw_town_scene(B);
    char t[32], v[16];
    snprintf(t, sizeof(t), "GOLD %lu", (unsigned long)W.gold);
    if (W.town_page == TOWN_MAIN) {
        label(B, T->name, 16, P_GOLD);
        snprintf(v, sizeof(v), "%dG", T->inn);
        draw_big(B, 0, "INN", P_WHITE, v, P_GOLD);
        draw_big(B, 1, "SHOP", P_WHITE, NULL, 0);
        draw_big(B, 2, "TALK", P_WHITE, NULL, 0);
        draw_big(B, 3, "LEAVE", P_SEL, NULL, 0);
        label(B, t, 140, P_GOLD_HI);
        return;
    }
    if (W.town_page == TOWN_SHOP_GEAR) {
        int h = W.shop_hero % NHERO, tier = T->tier;
        char title[24];
        snprintf(title, sizeof(title), "SHOP: %s", CLASSES[h].name);
        label(B, title, 16, P_GOLD);
        for (int slot = 0; slot < 2; slot++) {
            const equip_t *e = &EQUIP[h][slot][tier];
            int have = slot == EQ_WEAPON ? W.hero[h].weapon : W.hero[h].armor;
            if (have >= tier) snprintf(v, sizeof(v), have == tier ? "WORN" : "-");
            else snprintf(v, sizeof(v), "%dG", e->price);
            draw_big(B, slot, e->name, have >= tier ? P_TEXT_DIM : P_WHITE, v, have >= tier ? P_TEXT_DIM : W.gold >= e->price ? P_GOLD : P_HP_LOW);
        }
        char nx[24];
        snprintf(nx, sizeof(nx), "NEXT: %s", CLASSES[(h + 1) % NHERO].name);
        draw_big(B, 2, nx, P_WHITE, NULL, 0);
        draw_big(B, 3, "ITEMS", P_WHITE, NULL, 0);
        draw_big(B, 4, "BACK", P_SEL, NULL, 0);
        /* what the weapon would change */
        const equip_t *w0 = &EQUIP[h][EQ_WEAPON][W.hero[h].weapon], *w1 = &EQUIP[h][EQ_WEAPON][tier];
        if (W.hero[h].weapon < tier) {
            if (h == HERO_SABLE) snprintf(v, sizeof(v), "MAG +%d", w1->mag - w0->mag);
            else snprintf(v, sizeof(v), "ATK +%d", w1->atk - w0->atk);
            label(B, v, 124, P_HEAL);
        }
        label(B, t, 140, P_GOLD_HI);
        return;
    }
    label(B, "SHOP: ITEMS", 16, P_GOLD);
    for (int i = 0; i < IT_COUNT; i++) {
        char n[24];
        snprintf(n, sizeof(n), "%s x%d", ITEMS[i].tag, W.items[i]);
        snprintf(v, sizeof(v), "%dG", ITEMS[i].price);
        draw_big(B, i, n, P_WHITE, v, W.gold >= ITEMS[i].price ? P_GOLD : P_HP_LOW);
    }
    draw_big(B, IT_COUNT, "BACK", P_SEL, NULL, 0);
    label(B, t, 124, P_GOLD_HI);
}

/* ------------------------------------------------------------------ the menu */

static void menu_main(const band_t *B)
{
    char t[32];
    label(B, "LAMPLIGHT", 11, P_GOLD);
    snprintf(t, sizeof(t), "LAMPS %d/3", (W.lamps & 1) + (W.lamps >> 1 & 1) + (W.lamps >> 2 & 1));
    label(B, t, 21, P_GOLD_HI);
    bool fight = W.menu_from == MODE_BATTLE, title = W.menu_from == MODE_TITLE;
    static const char *const N[8] = {"RESUME", "PARTY", "ITEMS", "MAGIC", "MAP", "HELP", "SETTINGS", "SAVE"};
    for (int i = 0; i < 8; i++) {
        bool off = ((i == 2 || i == 3) && (fight || title)) || (i == 7 && title);
        draw_grid(B, i, i == 0 && title ? "BACK" : N[i], off ? P_TEXT_DIM : i == 0 ? P_SEL : P_TEXT, true);
    }
    int m = (int)(W.play_s / 60);
    snprintf(t, sizeof(t), "%luG  %d:%02d", (unsigned long)W.gold, m / 60, m % 60);
    label(B, t, 124, P_GOLD_HI);
    if (W.god) label(B, "TEST MODE", 135, P_HP_LOW);
    else if (W.mp.linked && W.mp.peer_valid && W.mp.in_battle && !fight) {
        label(B, "JOIN P2!", 135, D.blink ? P_GOLD_HI : P_HEAL);
    } else {
        snprintf(t, sizeof(t), W.mp.linked ? "2P LINKED!" : "BLE: %s", mp_state_name());
        label(B, t, 135, W.mp.linked ? P_HEAL : P_TEAL_HI);
    }
}

static void menu_party(const band_t *B)
{
    char t[40];
    if (W.menu_hero < NHERO) {
        int h = W.menu_hero;
        const hero_t *x = &W.hero[h];
        snprintf(t, sizeof(t), "%s THE %s", CLASSES[h].name, CLASSES[h].cls);
        label(B, t, 22, P_GOLD);
        blit_img(B, art_hero[h][0], 16, 16, LC - 8, 31 + D.my, 1, false);
        int y = 49;
        snprintf(t, sizeof(t), "LEVEL %d  NEXT %lu", x->lv,
                 (unsigned long)(x->lv < 30 ? exp_for_level(x->lv + 1) - x->exp : 0));
        label(B, t, y, P_WHITE);
        snprintf(t, sizeof(t), "HP %d/%d  MP %d/%d", x->hp, hero_max(h, ST_HP), x->mp, hero_max(h, ST_MP));
        label(B, t, y + 10, P_HP);
        snprintf(t, sizeof(t), "ATK %d  DEF %d", hero_stat(h, ST_ATK), hero_stat(h, ST_DEF));
        label(B, t, y + 20, P_WHITE);
        snprintf(t, sizeof(t), "MAG %d  SPD %d", hero_stat(h, ST_MAG), hero_stat(h, ST_SPD));
        label(B, t, y + 30, P_WHITE);
        label(B, EQUIP[h][EQ_WEAPON][x->weapon].name, y + 42, P_GOLD_HI);
        label(B, EQUIP[h][EQ_ARMOR][x->armor].name, y + 52, P_GOLD_HI);
        if (x->poison) label(B, "POISONED", y + 63, P_PURP_HI);
        else label(B, "TAP: BACK", y + 65, P_GREY);
        return;
    }
    label(B, "PARTY", 14, P_GOLD);
    for (int h = 0; h < NHERO; h++) {
        const hero_t *x = &W.hero[h];
        int y = 28 + h * 32 + D.my;
        blit_img(B, art_hero[h][0], 16, 16, 26, y + 6, 1, false);
        snprintf(t, sizeof(t), "%s  L%d", CLASSES[h].name, x->lv);
        draw_text(B, t, 48, y + 2, P_WHITE, 1);
        snprintf(t, sizeof(t), "HP %d/%d", x->hp, hero_max(h, ST_HP));
        draw_text(B, t, 48, y + 11, x->hp * 4 < hero_max(h, ST_HP) ? P_HP_LOW : P_HP, 1);
        snprintf(t, sizeof(t), "MP %d/%d", x->mp, hero_max(h, ST_MP));
        draw_text(B, t, 48, y + 20, P_MP, 1);
    }
    label(B, "TAP A HERO", 128, P_GREY);
}

static void menu_items(const band_t *B)
{
    char v[8];
    label(B, "ITEMS", 16, P_GOLD);
    for (int i = 0; i < IT_COUNT; i++) {
        snprintf(v, sizeof(v), "x%d", W.items[i]);
        draw_big(B, i, ITEMS[i].name, W.items[i] ? P_WHITE : P_TEXT_DIM, v, W.items[i] ? P_GOLD : P_TEXT_DIM);
    }
    draw_big(B, IT_COUNT, "BACK", P_SEL, NULL, 0);
}

static void menu_cast(const band_t *B)
{
    char t[32], v[8];
    const hero_t *w = &W.hero[HERO_WREN];
    snprintf(t, sizeof(t), "WREN  MP %d/%d", w->mp, hero_max(HERO_WREN, ST_MP));
    label(B, t, 16, P_GOLD);
    uint8_t sp[4];
    int n = game_field_spells(sp);
    for (int i = 0; i < n; i++) {
        snprintf(v, sizeof(v), "%d MP", SPELLS[sp[i]].mp);
        bool ok = w->hp > 0 && w->mp >= SPELLS[sp[i]].mp;
        draw_big(B, i, SPELLS[sp[i]].name, ok ? P_WHITE : P_TEXT_DIM, v, ok ? P_MP : P_TEXT_DIM);
    }
    draw_big(B, n, "BACK", P_SEL, NULL, 0);
}

static void menu_pick(const band_t *B)
{
    char t[32], v[16];
    snprintf(t, sizeof(t), "%s: WHO?", W.menu_ret == MENU_ITEMS ? ITEMS[W.menu_item].name : SPELLS[W.menu_spell].name);
    label(B, t, 16, P_GOLD);
    for (int h = 0; h < NHERO; h++) {
        const hero_t *x = &W.hero[h];
        if (x->hp <= 0) snprintf(v, sizeof(v), "FALLEN");
        else if (W.menu_ret == MENU_ITEMS && W.menu_item == IT_DEW) snprintf(v, sizeof(v), "MP %d/%d", x->mp, hero_max(h, ST_MP));
        else snprintf(v, sizeof(v), "%d/%d%s", x->hp, hero_max(h, ST_HP), x->poison ? "*" : "");
        draw_big(B, h, CLASSES[h].name, P_WHITE, v, x->hp <= 0 ? P_HP_LOW : x->poison ? P_PURP_HI : P_HP);
    }
    draw_big(B, NHERO, "BACK", P_SEL, NULL, 0);
    if (W.menu_ret == MENU_ITEMS) {
        snprintf(t, sizeof(t), "YOU HAVE %d", W.items[W.menu_item]);
        label(B, t, 112, P_GOLD_HI);
    } else {
        snprintf(t, sizeof(t), "WREN MP %d", W.hero[HERO_WREN].mp);
        label(B, t, 112, P_MP);
    }
}

static uint8_t map_colour(int t)
{
    switch (t) {
    case T_SEA: return P_WATER_DK;
    case T_GRASS: case T_FLOWERS: return P_GRASS;
    case T_FOREST: return P_LEAF_DK;
    case T_HILLS: return P_MOSS;
    case T_MOUNT: return P_STONE;
    case T_SAND: return P_SAND;
    case T_ROAD: case T_BRIDGE: return P_DIRT_HI;
    case T_SWAMP: return P_GRASS_DK;
    case T_ASH: return P_DGREY;
    case T_DUSK1: case T_DUSK2: case T_DUSK3: return P_PURP;
    case T_TOWN: return P_WHITE;
    case T_CAVE: case T_PEAK: case T_SPIRE: return P_GOLD;
    case T_WALL: return P_STONE_DEEP;
    case T_FLOOR: return P_STONE;
    case T_UP: case T_DOWN: return P_WHITE;
    case T_CHEST: return P_GOLD;
    case T_CHEST_OPEN: return P_WOOD;
    case T_ALTAR: case T_ALTAR_LIT: return P_FIRE_HI;
    case T_SPRING: return P_WATER_HI;
    default: return P_INK;
    }
}

static void menu_map(const band_t *B)
{
    int s = W.map == 0 ? 2 : 3, w = W.map == 0 ? OW_W : DG_N, h = W.map == 0 ? OW_H : DG_N;
    int x0 = LC - w * s / 2, y0 = LC - h * s / 2 + 4;
    for (int y = gfx_maxi(B->y0, y0); y < gfx_mini(B->y1, y0 + h * s); y++) {
        int ty = (y - y0) / s;
        for (int tx = 0; tx < w; tx++) {
            int t = map_tile(W.map, tx, ty);
            hspan(B, y, x0 + tx * s, x0 + tx * s + s, map_colour(t));
        }
    }
    if (mp_peer_same_map() && D.blink) fill_rect(B, x0 + W.mp.px * s - 1, y0 + W.mp.py * s - 1, s + 2, s + 2, P_TEAL_HI);
    if (D.blink) fill_rect(B, x0 + W.px * s - 1, y0 + W.py * s - 1, s + 2, s + 2, P_HP_LOW);
    char t[32];
    if (W.map == 0) snprintf(t, sizeof(t), "THE VALE");
    else snprintf(t, sizeof(t), "%s %d", PLACES[PL_MOSS + W.map - 1].name, W.floor + 1);
    label(B, t, 12, P_GOLD);
    label(B, "TAP: BACK", 138, P_GREY);
}

static void menu_help(const band_t *B)
{
    const help_page_t *h = &HELP[W.help_page % HELP_PAGES];
    label(B, h->title, 16, P_GOLD);
    for (int i = 0; i < HELP_LINES && h->line[i]; i++) label(B, h->line[i], 30 + i * 11, P_WHITE);
    int w = HELP_PAGES * 7 - 3, x = LC - w / 2, y = 112 + D.my;
    for (int i = 0; i < HELP_PAGES; i++) fill_rect(B, x + i * 7, y, 4, 4, i == W.help_page ? P_SEL : P_DGREY);
    label(B, W.help_page + 1 < HELP_PAGES ? "TAP: NEXT" : "TAP: DONE", 123, P_SEL);
}

static void menu_settings(const band_t *B)
{
    static const char *const SND[3] = {"OFF", "QUIET", "LOUD"};
    label(B, "SETTINGS", 16, P_GOLD);
    draw_big(B, 0, "SOUND", P_WHITE, SND[W.sound % 3], W.sound ? P_HEAL : P_GREY);
    draw_big(B, 1, "BATTLE", P_WHITE, W.battle_active ? "ACTIVE" : "WAIT", P_HEAL);
    draw_big(B, 2, "FIGHTS", P_WHITE, W.enc_fewer ? "FEWER" : "NORMAL", P_HEAL);
    draw_big(B, 3, "BLUETOOTH", P_TEAL_HI, mp_state_name(), W.mp.linked ? P_HEAL : W.mp.state != PLAT_MP_OFF ? P_GOLD : P_GREY);
    {
        int y = BIG_Y0 + 4 * BIG_DY + D.my, x = LC - BIG_BW / 2;
        if (y + BIG_BH > B->y0 && y < B->y1) {
            int hw = BIG_BW / 2 - 2;
            draw_box(B, x, y, hw, BIG_BH, P_PANEL, P_GOLD);
            draw_text(B, "LIBRARY", x + hw / 2 - text_width("LIBRARY", 1) / 2, y + 4, P_GOLD, 1);
            draw_box(B, x + hw + 4, y, hw, BIG_BH, P_PANEL, P_PANEL_HI);
            draw_text(B, "BACK", x + hw + 4 + hw / 2 - text_width("BACK", 1) / 2, y + 4, P_SEL, 1);
        }
    }
    label(B, W.battle_active ? "TIME KEEPS RUNNING" : "TIME STOPS TO PICK", 124, P_GREY);
}

static void menu_mp(const band_t *B)
{
    char sub[24];
    label(B, "BLUETOOTH", 11, P_TEAL_HI);
    if (W.mp.linked) {
        if (W.mp.rssi < 0) snprintf(sub, sizeof(sub), "%s %d DBM", W.mp.is_host ? "HOST" : "GUEST", (int)W.mp.rssi);
        else snprintf(sub, sizeof(sub), "YOU ARE %s", W.mp.is_host ? "HOST" : "GUEST");
        label(B, sub, 21, P_HEAL);
        draw_big(B, 0, "RESUME", P_SEL, NULL, 0);
        bool in_fight = W.menu_from == MODE_BATTLE;
        draw_big(B, 1, "WARP TO P2", in_fight ? P_TEXT_DIM : P_TEAL_HI, NULL, 0);
        if (W.mp.peer_valid && W.mp.in_battle && !in_fight) {
            draw_big(B, 2, "JOIN FIGHT", P_GOLD_HI, NULL, 0);
        } else {
            char v[8];
            snprintf(v, sizeof(v), "x%d", W.items[IT_TONIC]);
            draw_big(B, 2, "SEND TONIC", W.items[IT_TONIC] ? P_HEAL : P_TEXT_DIM, v, W.items[IT_TONIC] ? P_GOLD : P_TEXT_DIM);
        }
        draw_big(B, 3, "DISCONNECT", P_HP_LOW, NULL, 0);
        draw_big(B, 4, "BACK", P_WHITE, NULL, 0);
        mp_peer_place(sub, sizeof(sub));
        label(B, sub, 124, P_GOLD_HI);
        label(B, "CO-OP READY", 134, P_GREY);
    } else {
        bool a = W.mp.state == PLAT_MP_AUTO;
        bool h = W.mp.state == PLAT_MP_HOSTING;
        bool j = W.mp.state == PLAT_MP_SCANNING || W.mp.state == PLAT_MP_CONNECTING;
        bool o = W.mp.state == PLAT_MP_OFF;

        if (a) label(B, "AUTO: FINDING", 21, P_HEAL);
        else if (h) label(B, "HOSTING: WAIT", 21, D.blink ? P_TEAL_HI : P_WHITE);
        else if (W.mp.state == PLAT_MP_CONNECTING) label(B, "CONNECTING...", 21, P_GOLD);
        else if (j) label(B, "JOINING: SCAN", 21, D.blink ? P_GOLD_HI : P_WHITE);
        else label(B, "OFF (SOLO)", 21, P_GREY);

        draw_big(B, 0, a ? "> AUTO LINK" : "  AUTO LINK", a ? P_HEAL : P_WHITE, a ? "ON" : "", P_HEAL);
        draw_big(B, 1, h ? "> HOST GAME" : "  HOST GAME", h ? P_TEAL_HI : P_WHITE, h ? "ON" : "", P_HEAL);
        draw_big(B, 2, j ? "> JOIN GAME" : "  JOIN GAME", j ? P_GOLD_HI : P_WHITE, j ? "ON" : "", P_HEAL);
        draw_big(B, 3, o ? "> OFF (SOLO)" : "  TURN OFF", o ? P_GREY : P_HP_LOW, "", P_GREY);
        draw_big(B, 4, "BACK", P_SEL, NULL, 0);

        if (a) {
            label(B, "PUT 2 BOARDS NEAR", 124, P_TEAL_HI);
            label(B, "LINKS ITSELF", 134, P_GREY);
        } else if (h) {
            label(B, "YOU ARE HOST (P1)", 124, P_TEAL_HI);
            label(B, "P2: TAP JOIN", 134, P_GOLD_HI);
        } else if (j) {
            label(B, "LOOKING FOR HOST", 124, P_GOLD_HI);
            label(B, "P1: TAP HOST", 134, P_TEAL_HI);
        } else {
            label(B, "1:HOST  2:JOIN", 124, P_WHITE);
            label(B, "OR AUTO LINK", 134, P_TEAL_HI);
        }
    }
}

static void draw_menu(const band_t *B, int edge)
{
    for (int y = B->y0; y < B->y1 && y < edge; y++) hspan(B, y, gfx_xa[y], gfx_xb[y], P_NIGHT);
    if (edge < LH && edge - 1 >= B->y0 && edge - 1 < B->y1) hspan(B, edge - 1, gfx_xa[edge - 1], gfx_xb[edge - 1], P_GOLD);
    D.my = edge - LH;
    switch (W.menu) {
    case MENU_PARTY: menu_party(B); break;
    case MENU_ITEMS: menu_items(B); break;
    case MENU_CAST: menu_cast(B); break;
    case MENU_PICK: menu_pick(B); break;
    case MENU_MAP: menu_map(B); break;
    case MENU_HELP: menu_help(B); break;
    case MENU_SET: menu_settings(B); break;
    case MENU_MP: menu_mp(B); break;
    default: menu_main(B); break;
    }
    D.my = 0;
}

/* ------------------------------------------------------------------ title and ending */

static void stars(const band_t *B, uint8_t bg, int seed)
{
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
            uint32_t h = (uint32_t)(x * 73856093u) ^ (uint32_t)(y * 19349663u) ^ (uint32_t)seed;
            h = (h ^ (h >> 13)) * 0x5bd1e995u;
            row[x] = (h >> 24) < 3 ? ((h >> 20) & 1 ? P_WHITE : P_NIGHT_HI) : bg;
        }
    }
}

static void lamp(const band_t *B, int cx, int cy, float t, bool lit)
{
    /* the glow, dithered rings */
    if (lit) {
        int fl = (int)(sinf(t * 9) * 1.5f + sinf(t * 23) * 0.8f);
        for (int r = 26 + fl; r > 8; r -= 3) {
            uint8_t c = r > 20 ? P_FIRE_DK : r > 14 ? P_FIRE : P_GOLD;
            for (int y = gfx_maxi(B->y0, cy - r); y < gfx_mini(B->y1, cy + r); y++)
                for (int x = cx - r; x < cx + r; x++) {
                    int dx = x - cx, dy = y - cy;
                    if (dx * dx + dy * dy > r * r) continue;
                    if (r > 14 && ((x + y) & 1)) continue;
                    if (r > 20 && (x & 1)) continue;
                    pset(B, x, y, c);
                }
        }
    }
    fill_rect(B, cx - 1, cy + 9, 3, 40, P_INK);         /* the post */
    fill_rect(B, cx - 5, cy + 47, 11, 3, P_INK);
    fill_rect(B, cx - 7, cy - 10, 15, 2, P_INK);         /* the cap */
    fill_rect(B, cx - 5, cy - 12, 11, 2, P_INK);
    fill_rect(B, cx - 6, cy - 8, 13, 16, P_INK);         /* the glass */
    fill_rect(B, cx - 5, cy - 7, 11, 14, lit ? P_GOLD_HI : P_NIGHT_HI);
    if (lit) {
        int h = 6 + (int)(sinf(t * 11) * 1.5f);
        fill_rect(B, cx - 2, cy + 3 - h, 5, h, P_FIRE);
        fill_rect(B, cx - 1, cy + 4 - h + 2, 3, h - 2, P_WHITE);
    }
    fill_rect(B, cx - 6, cy + 7, 13, 2, P_INK);
}

static void draw_title(const band_t *B)
{
    stars(B, P_NIGHT, 7);
    for (int y = gfx_maxi(B->y0, 128); y < B->y1; y++) hspan(B, y, 0, LW, P_LEAF_DK);
    lamp(B, LC, 72, W.t, true);
    draw_label(B, "LAMPLIGHT", 24, P_GOLD_HI, 2);
    if (game_has_save()) {
        D.my = 64;
        draw_big(B, 0, "CONTINUE", P_SEL, NULL, 0);
        draw_big(B, 1, W.title_sure ? "TAP AGAIN: ERASE" : "NEW GAME", W.title_sure ? P_HP_LOW : P_WHITE, NULL, 0);
        D.my = 0;
    } else if (D.blink) {
        draw_label(B, "TAP TO BEGIN", 106, P_WHITE, 1);
    }
    draw_label(B, "PWR: MENU", 131, P_GREY, 1);
}

static void draw_end(const band_t *B)
{
    /* dawn: night at the top giving way to gold at the hills */
    static const uint8_t SKY[6] = {P_NIGHT, P_PURP_DK, P_PURP, P_PINK_DK, P_FIRE, P_GOLD_HI};
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *row = gfx_row(B, y);
        float f = clampf((y - 10) / 110.0f + W.end_t / 120.0f, 0, 0.999f);
        int k = (int)(f * 5), frac = (int)((f * 5 - k) * 4);
        for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) row[x] = (((x + y) & 3) < frac) ? SKY[k + 1] : SKY[k];
    }
    for (int y = gfx_maxi(B->y0, 120); y < B->y1; y++) hspan(B, y, 0, LW, P_LEAF_DK);
    fill_circle(B, LC, 122, 12, P_GOLD_HI);   /* the sun coming up */
    for (int y = gfx_maxi(B->y0, 120); y < B->y1; y++) hspan(B, y, 0, LW, y < 124 ? P_LEAF : P_LEAF_DK);
    static const char *const LINES[] = {
        "The Hollow King", "is gone.", "", "Dawn breaks over", "the Vale.", "", "The three Great", "Lamps burn bright",
        "once more.", "", "BRAM, SABLE and", "WREN walk home", "to Hearth.", "", "", "THANK YOU", "FOR PLAYING",
        "LAMPLIGHT", "",
    };
    int n = (int)(sizeof(LINES) / sizeof(LINES[0]));
    int y0 = 150 - (int)(W.end_t * 9);
    for (int i = 0; i < n; i++) {
        int y = y0 + i * 12;
        if (y < 8 || y > 112) continue;
        draw_label(B, LINES[i], y, i >= 15 ? P_GOLD_HI : P_WHITE, 1);
    }
    int ys = y0 + n * 12;
    if (ys < 8) ys = 8 + ((int)W.end_t & 0);
    if (ys < 112) {
        char t[32];
        int m = (int)(W.play_s / 60);
        snprintf(t, sizeof(t), "LEVEL %d  TIME %d:%02d", W.hero[0].lv, m / 60, m % 60);
        draw_label(B, t, gfx_maxi(ys, 40), P_WHITE, 1);
        snprintf(t, sizeof(t), "%lu BATTLES", (unsigned long)W.battles);
        draw_label(B, t, gfx_maxi(ys, 40) + 12, P_WHITE, 1);
    }
}

/* ------------------------------------------------------------------ text box, banner, iris */

void draw_msgbox(const band_t *B)
{
    if (!W.msg_n) return;
    const int y0 = 28, h = 38;
    if (B->y1 <= y0 || B->y0 >= y0 + h) return;
    draw_box(B, 12, y0, LW - 24, h, P_PANEL, P_PANEL_EDGE);
    const char *s = W.msg[0];
    int line = 0;
    char buf[24];
    while (*s && line < 3) {
        int n = 0;
        while (s[n] && s[n] != '\n' && n < 20) n++;
        memcpy(buf, s, (size_t)n);
        buf[n] = 0;
        draw_text(B, buf, LC - text_width(buf, 1) / 2, y0 + 5 + line * 10, P_TEXT, 1);
        s += n;
        if (*s == '\n') s++;
        line++;
    }
    if (D.blink && W.msg_t > 0.15f) {   /* more to read: a little arrow */
        int x = LC + 50, y = y0 + h - 7;
        for (int k = 0; k < 3; k++) hspan(B, y + k, x - 2 + k, x + 3 - k, P_SEL);
    }
}

static void draw_banner(const band_t *B)
{
    if (W.banner_t <= 0 || W.msg_n) return;
    int y = W.mode == MODE_BATTLE ? 66 : 112, w = text_width(W.banner, 1) + 10;
    if (B->y1 <= y - 3 || B->y0 >= y + 10) return;
    draw_box(B, LC - w / 2, y - 3, w, 13, P_INK, P_GOLD);
    draw_text(B, W.banner, LC - text_width(W.banner, 1) / 2, y, P_GOLD_HI, 1);
}

static void draw_iris(const band_t *B)
{
    if (W.wipe <= 0) return;
    float r = VIEW_R * (1 - W.wipe) + 0.5f;
    for (int y = B->y0; y < B->y1; y++) {
        float dy = y - LC, q = r * r - dy * dy;
        int hw = q > 0 ? (int)sqrtf(q) : -1;
        if (hw < 0) {
            hspan(B, y, 0, LW, P_BG);
            continue;
        }
        hspan(B, y, 0, LC - hw, P_BG);
        hspan(B, y, LC + hw + 1, LW, P_BG);
    }
}

/* ------------------------------------------------------------------ the frame */

void draw_prepare(void)
{
    float fx = W.fx + (W.px - W.fx) * W.mv, fy = W.fy + (W.py - W.fy) * W.mv;
    D.cam_x = (int)lroundf(fx * TS) + TS / 2;
    D.cam_y = (int)lroundf(fy * TS) + TS / 2;
    D.blink = ((int)(W.t * 2.5f) & 1) == 0;
    D.frame = (int)(W.t * 1.6f) & 1;
    memset(D.ring, 0, sizeof(D.ring));
    int gx, gy;
    if (W.mode == MODE_FIELD && !W.msg_n) {
        if (mp_peer_same_map()) {
            int pwx, pwy;
            mp_peer_world_xy(&pwx, &pwy);
            float pdx = (float)(pwx - D.cam_x), pdy = (float)(pwy - D.cam_y);
            if (pdx * pdx + pdy * pdy > 2 * TS * TS) {
                int s = ring_seg(atan2f(pdy, pdx));
                D.ring[s] = P_TEAL_HI;
                D.ring[(s + 1) % NSEG] = P_TEAL;
                D.ring[(s + NSEG - 1) % NSEG] = P_TEAL;
            }
        }
        if (game_goal(&gx, &gy)) {
            float dx = gx * TS + TS / 2 - D.cam_x, dy = gy * TS + TS / 2 - D.cam_y;
            if (dx * dx + dy * dy > 4 * TS * TS) {   /* near enough to see: no marker */
                int s = ring_seg(atan2f(dy, dx));
                D.ring[s] = P_GOLD;
                D.ring[(s + 1) % NSEG] = P_GOLD_DK;
                D.ring[(s + NSEG - 1) % NSEG] = P_GOLD_DK;
            }
        }
    }
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;
    if (W.mode == MODE_MENU) {
        int edge = (int)(clampf(W.menu_anim, 0, 1) * LH + 0.5f);
        draw_menu(B, edge);
        draw_banner(B);
        return;
    }
    switch (W.mode) {
    case MODE_TITLE: draw_title(B); break;
    case MODE_FIELD:
        draw_field(B);
        draw_field_hud(B);
        break;
    case MODE_TOWN: draw_town(B); break;
    case MODE_BATTLE: battle_draw(B); break;
    case MODE_END: draw_end(B); break;
    default: break;
    }
    draw_msgbox(B);
    draw_banner(B);
    draw_iris(B);
    gfx_clip(false);
    ring_draw(B, D.ring);
    gfx_clip(true);
}

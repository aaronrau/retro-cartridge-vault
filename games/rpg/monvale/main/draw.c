// Monster Vale band renderer:
// Walking Fantasy World (w/ Camp Sign), Live World Map, 64-Creature Encyclopedia (DEX),
// System Menu, Clean 3-Button Combat, and Streamlined 2P Bet PvP!
#include "game_int.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t s_ring[NSEG];
static int s_cam_x, s_cam_y;

static void draw_btn(const band_t *B, int x, int y, int w, int h,
                     uint8_t fill, uint8_t edge, const char *txt, uint8_t tc)
{
    draw_box(B, x, y, w, h, fill, edge);
    int tw = text_width(txt, 1);
    draw_text(B, txt, x + (w - tw) / 2, y + (h - 7) / 2, tc, 1);
}

static void draw_btn2(const band_t *B, int x, int y, int w, int h,
                      uint8_t fill, uint8_t edge, const char *l1, uint8_t c1,
                      const char *l2, uint8_t c2)
{
    draw_box(B, x, y, w, h, fill, edge);
    int w1 = text_width(l1, 1), w2 = text_width(l2, 1);
    draw_text(B, l1, x + (w - w1) / 2, y + 3,  c1, 1);
    draw_text(B, l2, x + (w - w2) / 2, y + 12, c2, 1);
}

static uint8_t hp_color(int hp, int max_hp)
{
    if (max_hp <= 0) return P_HP;
    float f = (float)hp / (float)max_hp;
    if (f > 0.50f) return P_HP;
    if (f > 0.24f) return P_HP_MID;
    return P_HP_LOW;
}

static uint8_t tile_map_color(uint8_t t)
{
    switch (t) {
    case WT_GRASS:      return P_GRASS;
    case WT_TALL:       return P_TALL;
    case WT_ROAD:       return P_ROAD;
    case WT_PLAZA:      return P_PLAZA;
    case WT_SAND:       return P_SAND;
    case WT_TIDEGRASS:  return P_AQUA;
    case WT_ASH:        return P_ASH;
    case WT_EMBERGRASS: return P_FIRE;
    case WT_STAR:       return P_STAR_G;
    case WT_STARGRASS:  return P_SHAD;
    case WT_WATER:      return P_WATER;
    case WT_LAVA:       return P_LAVA;
    case WT_TREE:       return P_TREE_DK;
    case WT_ROCK:       return P_ROCK_DK;
    case WT_SHRINE:     return P_SHRINE_HI;
    case WT_SIGN:       return P_GOLD;
    default:            return P_BG;
    }
}

static void draw_tile(const band_t *B, uint8_t t, int sx, int sy, int tx, int ty)
{
    switch (t) {
    case WT_GRASS:
        fill_rect(B, sx, sy, TS, TS, P_GRASS);
        if (((tx * 7 + ty * 13) & 3) == 0) {
            pset(B, sx + 4, sy + 5, P_GRASS_HI);
            pset(B, sx + 11, sy + 11, P_GRASS_DK);
        }
        break;
    case WT_TALL:
        fill_rect(B, sx, sy, TS, TS, P_GRASS_DK);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 3, 2, 10, P_TALL);
            pset(B, sx + i, sy + 2, P_TALL_HI);
        }
        break;
    case WT_ROAD:
        fill_rect(B, sx, sy, TS, TS, P_ROAD);
        pset(B, sx + 3, sy + 4, P_ROAD_DK);
        pset(B, sx + 11, sy + 10, P_ROAD_DK);
        break;
    case WT_PLAZA:
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        hspan(B, sy, sx, sx + TS - 1, P_PLAZA_DK);
        for (int y = sy; y < sy + TS; y++) pset(B, sx, y, P_PLAZA_DK);
        break;
    case WT_SAND:
        fill_rect(B, sx, sy, TS, TS, P_SAND);
        if (((tx + ty) & 1) == 0) pset(B, sx + 6, sy + 9, P_SAND_DK);
        break;
    case WT_TIDEGRASS:
        fill_rect(B, sx, sy, TS, TS, P_SAND_DK);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 4, 2, 9, P_AQUA_DK);
            pset(B, sx + i, sy + 3, P_AQUA_HI);
        }
        break;
    case WT_ASH:
        fill_rect(B, sx, sy, TS, TS, P_ASH);
        if (((tx * 5 + ty * 3) & 3) == 0) pset(B, sx + 8, sy + 6, P_ASH_DK);
        break;
    case WT_EMBERGRASS:
        fill_rect(B, sx, sy, TS, TS, P_ASH_DK);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 4, 2, 9, P_FIRE_DK);
            pset(B, sx + i, sy + 3, P_FIRE_HI);
        }
        break;
    case WT_STAR:
        fill_rect(B, sx, sy, TS, TS, P_STAR_G);
        if (((tx * 11 + ty * 5) & 3) == 0) pset(B, sx + 5, sy + 7, P_STAR_HI);
        break;
    case WT_STARGRASS:
        fill_rect(B, sx, sy, TS, TS, P_STAR_DK);
        for (int i = 2; i < 14; i += 4) {
            fill_rect(B, sx + i, sy + 3, 2, 10, P_SHAD_DK);
            pset(B, sx + i, sy + 2, P_SHAD_HI);
        }
        break;
    case WT_WATER: {
        int wave = ((int)(W.t * 3.0f) + tx + ty) & 3;
        fill_rect(B, sx, sy, TS, TS, P_WATER);
        hspan(B, sy + 4 + wave, sx + 2, sx + 7, P_WATER_HI);
        hspan(B, sy + 11 - wave, sx + 8, sx + 13, P_WATER_HI);
        break;
    }
    case WT_LAVA: {
        int pulse = ((int)(W.t * 4.0f) + tx) & 1;
        fill_rect(B, sx, sy, TS, TS, P_LAVA);
        fill_rect(B, sx + 3, sy + 4 + pulse, 6, 3, P_LAVA_HI);
        fill_rect(B, sx + 9, sy + 10 - pulse, 4, 2, P_GOLD);
        break;
    }
    case WT_TREE:
        fill_rect(B, sx, sy, TS, TS, P_GRASS_DK);
        fill_rect(B, sx + 6, sy + 10, 4, 5, P_WOOD_DK);
        fill_circle(B, sx + 8, sy + 7, 6, P_TREE_DK);
        fill_circle(B, sx + 7, sy + 6, 4, P_TREE);
        pset(B, sx + 6, sy + 4, P_TREE_HI);
        break;
    case WT_ROCK:
        fill_rect(B, sx, sy, TS, TS, P_ASH_DK);
        fill_circle(B, sx + 8, sy + 9, 6, P_ROCK_DK);
        fill_circle(B, sx + 7, sy + 8, 4, P_ROCK);
        pset(B, sx + 6, sy + 6, P_ROCK_HI);
        break;
    case WT_SHRINE:
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        fill_rect(B, sx + 2, sy + 9, 12, 5, P_STONE);
        fill_circle(B, sx + 8, sy + 6, 4, P_SHRINE);
        fill_rect(B, sx + 7, sy + 4, 2, 5, P_SHRINE_HI);
        fill_rect(B, sx + 6, sy + 5, 4, 2, P_SHRINE_HI);
        break;
    case WT_SIGN:
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        fill_rect(B, sx + 7, sy + 10, 2, 5, P_WOOD_DK);
        draw_box(B, sx + 2, sy + 2, 12, 9, P_WOOD, P_GOLD);
        hspan(B, sy + 5, sx + 4, sx + 11, P_CREAM);
        hspan(B, sy + 8, sx + 4, sx + 9,  P_GOLD);
        break;
    default:
        fill_rect(B, sx, sy, TS, TS, P_PLAZA);
        break;
    }
}

void draw_prepare(void)
{
    float wx = ((float)W.fx + (float)(W.px - W.fx) * W.mv) * (float)TS + 8.0f;
    float wy = ((float)W.fy + (float)(W.py - W.fy) * W.mv) * (float)TS + 8.0f;
    s_cam_x = (int)(wx + 0.5f) - LC;
    s_cam_y = (int)(wy + 0.5f) - LC;

    memset(s_ring, 0, sizeof(s_ring));
    if (W.mode == MODE_FIELD) {
        int best_npc = -1, best_d = 999999;
        for (int i = 0; i < NPC_CNT; i++) {
            int dx = NPCS[i].x - W.px, dy = NPCS[i].y - W.py;
            int d = dx * dx + dy * dy;
            if (d > 9 && d < best_d) { best_d = d; best_npc = i; }
        }
        if (best_npc >= 0) {
            float ang = atan2f((float)(NPCS[best_npc].y - W.py), (float)(NPCS[best_npc].x - W.px));
            s_ring[ring_seg(ang)] = P_GOLD;
        }
        if (W.mp.linked && W.mp.peer_valid) {
            float dx = (float)(W.mp.px - W.px), dy = (float)(W.mp.py - W.py);
            if (dx * dx + dy * dy > 4.0f) {
                int seg = ring_seg(atan2f(dy, dx));
                s_ring[seg] = P_TEAL_HI;
                s_ring[(seg + 1) % NSEG] = P_TEAL;
            }
        }
    }
}

/* --- 1. First-Boot Starter Selection --- */
static void draw_starter(const band_t *B)
{
    uint8_t sp = W.starter_idx % 3;
    uint8_t ec = EL_COLORS[mon_sp_elem(sp)];

    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "PICK ONE", 14, P_GOLD, 1);

    fill_circle(B, LC, 52, 22, P_PANEL);
    ring_circle(B, LC, 52, 22, ec);
    int bob = (int)(sinf(W.t * 4.0f) * 2.0f);
    blit_img(B, mons_sprite(sp), 16, 16, LC - 16, 36 + bob, 2, false, 0);

    draw_btn(B, 22, 43, 20, 18, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B, 113, 43, 20, 18, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);

    for (int i = 0; i < 3; i++)
        fill_circle(B, LC - 10 + i * 10, 79, i == sp ? 3 : 2, i == sp ? ec : P_DGREY);

    draw_label(B, mon_sp_name(sp), 87, ec, 1);
    draw_label(B, EL_NAMES[mon_sp_elem(sp)], 96, P_CREAM, 1);

    draw_btn(B, 38, 108, 79, 19, P_LEAF_DK, P_GOLD, "GO!", P_WHITE);
}

/* --- 2. Walking-Around Fantasy Overworld (Lower Buttons: MAP | MENU; Side Button: DEX!) --- */
static void draw_field(const band_t *B)
{
    int tx0 = (s_cam_x / TS) - 1;
    int ty0 = (s_cam_y / TS) - 1;
    int tx1 = ((s_cam_x + LW) / TS) + 1;
    int ty1 = ((s_cam_y + LH) / TS) + 1;
    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * TS - s_cam_y;
        if (sy + TS <= B->y0 || sy >= B->y1) continue;
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TS - s_cam_x;
            if (sx + TS <= 0 || sx >= LW) continue;
            draw_tile(B, world_tile(tx, ty), sx, sy, tx, ty);
        }
    }

    /* 4 NPC Tamers */
    for (int i = 0; i < NPC_CNT; i++) {
        int nx = NPCS[i].x * TS - s_cam_x;
        int ny = NPCS[i].y * TS - s_cam_y;
        if (nx > -16 && nx < LW && ny > -16 && ny < LH) {
            fill_rect(B, nx + 3, ny + 13, 10, 3, P_SHADOW);
            blit_img(B, art_npc[i], 16, 16, nx, ny, 1, false, 0);
            draw_text(B, NPCS[i].name, nx - 2, ny - 8, P_GOLD, 1);
        }
    }

    /* Live Walking Player 2 Companion */
    if (W.mp.linked && W.mp.peer_valid) {
        int p2wx, p2wy;
        mp_peer_world_xy(&p2wx, &p2wy);
        int sx = p2wx - s_cam_x;
        int sy = p2wy - s_cam_y;
        if (sx > -16 && sx < LW && sy > -16 && sy < LH) {
            int pose = (W.mp.dir == DIR_UP) ? 1 : (W.mp.dir == DIR_DOWN ? 0 : 2);
            bool flip = (W.mp.dir == DIR_LEFT);
            fill_rect(B, sx + 3, sy + 13, 10, 3, P_SHADOW);
            blit_img(B, art_p2[pose], 16, 16, sx, sy, 1, flip, 0);
            draw_box(B, sx + 1, sy - 9, 14, 9, P_NIGHT, P_GOLD);
            draw_text(B, "P2", sx + 3, sy - 8, P_GOLD, 1);
        }
    }

    /* Local Player */
    int ppose = (W.dir == DIR_UP) ? 1 : (W.dir == DIR_DOWN ? 0 : 2);
    bool pflip = (W.dir == DIR_LEFT);
    int bob = ((W.px != W.fx || W.py != W.fy) && ((int)(W.mv * 4.0f) & 1)) ? -1 : 0;
    fill_rect(B, LC - 5, LC + 5, 10, 3, P_SHADOW);
    blit_img(B, art_player[ppose], 16, 16, LC - 8, LC - 8 + bob, 1, pflip, 0);

    ring_draw(B, s_ring);

    /* Top Zone pill + green HP bar */
    draw_box(B, 44, 11, 67, 11, P_NIGHT, W.mp.linked ? P_TEAL_HI : P_PANEL_EDGE);
    char top[16];
    if (W.mp.linked) snprintf(top, sizeof(top), "%s 2P", ZONE_NAMES[world_zone(W.px, W.py)]);
    else snprintf(top, sizeof(top), "%s", ZONE_NAMES[world_zone(W.px, W.py)]);
    top[10] = '\0';
    draw_label(B, top, 13, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);
    if (W.nmon > 0) {
        const mon_t *lead = &W.box[0];
        int mhp = mon_max_hp(lead->sp, lead->lv);
        draw_bar(B, 48, 23, 59, 3, (float)lead->hp / (float)(mhp > 0 ? mhp : 1),
                 hp_color(lead->hp, mhp), P_DGREY);
    }

    /* Slim Lower Rim Buttons: Left = MAP, Right = MENU (Side BOOT button opens DEX!) */
    draw_btn(B, 38, 126, 37, 12, P_PANEL, P_AQUA_HI, "MAP", P_AQUA_HI);
    draw_btn(B, 80, 126, 37, 12, W.mp.linked ? P_TEAL : P_PANEL,
             W.mp.linked ? P_GOLD : P_PANEL_EDGE, "MENU", W.mp.linked ? P_INK : P_CREAM);
}

/* --- 3. Live 48x48 World Map (MODE_MAP) --- */
static void draw_map(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "WORLD MAP", 11, P_GOLD, 1);

    /* Render all 48x48 tiles at 2x (96x96) centered at x=29..125, y=22..118 */
    const int ox = 29, oy = 22;
    draw_box(B, ox - 1, oy - 1, 98, 98, P_BG, P_PANEL_EDGE);
    for (int ty = 0; ty < MAP_H; ty++) {
        int sy = oy + ty * 2;
        if (sy + 2 <= B->y0 || sy >= B->y1) continue;
        for (int tx = 0; tx < MAP_W; tx++)
            fill_rect(B, ox + tx * 2, sy, 2, 2, tile_map_color(world_tiles[ty][tx]));
    }

    /* 4 NPC markers (gold squares) */
    for (int i = 0; i < NPC_CNT; i++)
        fill_rect(B, ox + NPCS[i].x * 2 - 1, oy + NPCS[i].y * 2 - 1, 3, 3, P_GOLD);

    /* Player 2 live blinking teal marker */
    bool blink = (((int)(W.t * 5.0f)) & 1) != 0;
    if (W.mp.linked && W.mp.peer_valid) {
        int p2x = ox + clampi(W.mp.px, 0, MAP_W - 1) * 2;
        int p2y = oy + clampi(W.mp.py, 0, MAP_H - 1) * 2;
        fill_rect(B, p2x - 1, p2y - 1, 4, 4, blink ? P_TEAL_HI : P_WHITE);
    }

    /* Local player blinking white/red marker */
    int px = ox + clampi(W.px, 0, MAP_W - 1) * 2;
    int py = oy + clampi(W.py, 0, MAP_H - 1) * 2;
    fill_rect(B, px - 1, py - 1, 4, 4, blink ? P_WHITE : P_RED);

    /* Bottom: DEX | BACK */
    draw_btn(B, 34, 122, 41, 14, P_SHAD_DK, P_GOLD, "DEX", P_GOLD);
    draw_btn(B, 80, 122, 41, 14, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

/* --- 4. 64-Creature Encyclopedia (MODE_DEX — Bit-Packed ROM Reference!) --- */
static void draw_dex(const band_t *B)
{
    uint8_t sp = W.dex_idx % MON_SPECIES;
    bool seen = dex_is_seen(sp);
    bool caught = dex_is_caught(sp);
    uint8_t el = mon_sp_elem(sp);
    uint8_t ec = EL_COLORS[el];

    fill_rect(B, 0, 0, LW, LH, P_NIGHT);

    /* Header: caught count / 64 */
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    draw_label(B, hdr, 12, P_GOLD, 1);

    /* Creature # & Name */
    char nm[24];
    if (seen) snprintf(nm, sizeof(nm), "#%02u %s%s", (unsigned)(sp + 1), mon_sp_name(sp), caught ? "*" : "");
    else      snprintf(nm, sizeof(nm), "#%02u ???", (unsigned)(sp + 1));
    draw_label(B, nm, 22, seen ? (caught ? P_GOLD : P_WHITE) : P_GREY, 1);

    /* Creature 2x portrait (silhouette if unseen!) + < > step buttons */
    fill_circle(B, LC, 51, 18, P_PANEL);
    ring_circle(B, LC, 51, 18, seen ? ec : P_DGREY);
    int bob = seen ? (int)(sinf(W.t * 4.0f) * 1.5f) : 0;
    blit_img(B, mons_sprite(sp), 16, 16, LC - 16, 35 + bob, 2, false, seen ? 0 : P_DGREY);
    draw_btn(B, 22, 43, 18, 16, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B, 115, 43, 18, 16, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);

    if (seen) {
        /* Element, Rarity & Home Biome */
        char info[28];
        snprintf(info, sizeof(info), "%s %s %s", EL_SHORT[el], RAR_NAMES[mon_sp_rarity(sp)],
                 ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B, info, 72, ec, 1);

        /* Base Attack / HP / Def / Spd from bit-packed ROM */
        char st1[24], st2[24];
        snprintf(st1, sizeof(st1), "HP%d  ATK%d", mon_sp_base_hp(sp), mon_sp_base_atk(sp));
        snprintf(st2, sizeof(st2), "DEF%d SPD%d", mon_sp_base_def(sp), mon_sp_base_spd(sp));
        draw_label(B, st1, 82, P_WHITE, 1);
        draw_label(B, st2, 90, P_CREAM, 1);

        /* Strengths (+) & Weaknesses (-) directly from 12-byte bitmask table */
        char sm[16], wm[16], l1[24], l2[24];
        elem_mask_str(ELEM_STRONG_MASK[el], sm, sizeof(sm));
        elem_mask_str(ELEM_WEAK_MASK[el], wm, sizeof(wm));
        snprintf(l1, sizeof(l1), "+%s", sm);
        snprintf(l2, sizeof(l2), "-%s", wm);
        draw_text(B, l1, 26, 100, P_HP, 1);
        draw_text(B, l2, 82, 100, P_FIRE_HI, 1);
    } else {
        draw_label(B, "NOT FOUND YET", 74, P_GREY, 1);
        char bio[24];
        snprintf(bio, sizeof(bio), "IN: %s", ZONE_NAMES[mon_sp_biome(sp) < Z_COUNT ? mon_sp_biome(sp) : Z_MEADOW]);
        draw_label(B, bio, 86, P_GOLD, 1);
        char rr[20];
        snprintf(rr, sizeof(rr), "TIER: %s", RAR_NAMES[mon_sp_rarity(sp)]);
        draw_label(B, rr, 97, P_AQUA_HI, 1);
    }

    /* Bottom fast-jump & back controls (100% inside round bezel!) */
    draw_btn(B, 30, 114, 27, 15, P_PANEL, P_PANEL_EDGE, "<<", P_GOLD);
    draw_btn(B, 60, 114, 35, 15, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
    draw_btn(B, 98, 114, 27, 15, P_PANEL, P_PANEL_EDGE, ">>", P_GOLD);
}

/* --- 5. System Menu (MODE_MENU) --- */
static void draw_menu(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "SYSTEM", 13, P_GOLD, 1);

    char dex_l[20], bt_l[20];
    snprintf(dex_l, sizeof(dex_l), "DEX %d/%d", dex_count(W.dex_caught), MON_SPECIES);
    snprintf(bt_l, sizeof(bt_l), "2P: %s", mp_state_name());
    const char *snd = (W.sound == 0) ? "SND: OFF" : (W.sound == 1 ? "SND: LOW" : "SND: ON");

    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 0 * BIG_DY, BIG_BW, BIG_BH, P_SHAD_DK, P_GOLD, dex_l, P_GOLD);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 1 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, "MY TEAM", P_WHITE);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 2 * BIG_DY, BIG_BW, BIG_BH, W.mp.linked ? P_TEAL : P_PANEL,
             W.mp.linked ? P_GOLD : P_PANEL_EDGE, bt_l, W.mp.linked ? P_INK : P_AQUA_HI);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 3 * BIG_DY, BIG_BW, BIG_BH, P_PANEL,   P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_FIRE_DK, P_GOLD, "LIBRARY", P_GOLD);
    draw_btn(B, LC + 2,          BIG_Y0 + 4 * BIG_DY, 51, BIG_BH, P_LEAF_DK, P_GOLD, "BACK",    P_WHITE);
}

/* --- 6. Ultra-Clean 3-Button, Message-Free Battle Screen --- */
static void draw_battle(const band_t *B_band)
{
    uint8_t sky = P_NIGHT, floor_c = P_STAR_DK;
    if (B.biome == Z_MEADOW)      { sky = P_NIGHT;   floor_c = P_GRASS_DK; }
    else if (B.biome == Z_EMBER)  { sky = P_ASH_DK;  floor_c = P_FIRE_DK; }
    else if (B.biome == Z_LAGOON) { sky = P_AQUA_DK; floor_c = P_WATER_DK; }
    fill_rect(B_band, 0, 0, LW, 50, sky);
    fill_rect(B_band, 0, 50, LW, 34, floor_c);
    fill_rect(B_band, 0, 84, LW, LH - 84, P_NIGHT);
    fill_circle(B_band, 112, 46, 15, P_SHADOW);
    fill_circle(B_band, 42, 76, 15, P_SHADOW);

    if (B.type == BTYPE_PVP)
        draw_label(B_band, B.pvp_has_bet ? "PVP BET!" : "VS P2", 11, B.pvp_has_bet ? P_GOLD : P_TEAL_HI, 1);
    else if (B.type == BTYPE_NPC)
        draw_label(B_band, "NPC", 11, P_AQUA_HI, 1);
    else
        draw_label(B_band, "WILD", 11, P_LEAF_HI, 1);

    const mon_t *fm = &B.foe[B.foe_cur];
    const mon_t *pm = &B.my[B.my_cur];
    int fmax = mon_max_hp(fm->sp, fm->lv);
    int pmax = mon_max_hp(pm->sp, pm->lv);

    /* Enemy Card */
    draw_box(B_band, 33, 21, 61, 22, P_NIGHT, EL_COLORS[mon_sp_elem(fm->sp)]);
    char fn[16];
    snprintf(fn, sizeof(fn), fm->lv >= 10 ? "%.5s L%d" : "%.6s L%d", mon_sp_name(fm->sp), fm->lv);
    draw_text(B_band, fn, 36, 23, P_WHITE, 1);
    for (int i = 0; i < B.foe_n; i++) {
        uint8_t dc = (B.foe[i].hp > 0) ? (i == B.foe_cur ? P_GOLD : P_HP) : P_DGREY;
        fill_circle(B_band, 39 + i * 7, 33, 2, dc);
    }
    draw_bar(B_band, 36, 37, 55, 4, (float)fm->hp / (float)(fmax > 0 ? fmax : 1),
             hp_color(fm->hp, fmax), P_DGREY);

    /* Enemy Sprite */
    int fx = 96, fy = 20;
    if (B.foe_hit_t > 0) fx += (((int)(B.foe_hit_t * 30.0f)) & 1) ? 3 : -3;
    if (B.foe_act_t > 0) { fx -= 5; fy += 3; }
    uint8_t ftint = (B.foe_hit_t > 0 && (((int)(B.foe_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;
    if (B.stage == BST_TAME && B.tame_t > 0.28f) {
        int shk = (int)(sinf(B.tame_t * 26.0f) * 3.0f);
        fill_circle(B_band, 112 + shk, 37, 7, P_CRYSTAL);
        ring_circle(B_band, 112 + shk, 37, 7, P_GOLD);
        fill_circle(B_band, 112 + shk, 37, 2, P_WHITE);
    } else if (fm->hp > 0) {
        blit_img(B_band, mons_sprite(fm->sp), 16, 16, fx, fy, 2, false, ftint);
    }

    if (B.stage == BST_TAME && B.tame_t <= 0.28f) {
        float u = B.tame_t / 0.28f;
        int cx = (int)(44.0f + (112.0f - 44.0f) * u);
        int cy = (int)(68.0f + (37.0f - 68.0f) * u - sinf(u * PI_F) * 22.0f);
        fill_circle(B_band, cx, cy, 4, P_CRYSTAL);
        pset(B_band, cx, cy, P_WHITE);
    }

    /* Player Sprite */
    int px = 26, py = 51;
    if (B.my_hit_t > 0) px += (((int)(B.my_hit_t * 30.0f)) & 1) ? -3 : 3;
    if (B.my_act_t > 0) { px += 5; py -= 3; }
    uint8_t ptint = (B.my_hit_t > 0 && (((int)(B.my_hit_t * 25.0f)) & 1)) ? P_WHITE : 0;
    if (pm->hp > 0)
        blit_img(B_band, mons_sprite(pm->sp), 16, 16, px, py, 2, true, ptint);

    if (B.fx_t > 0) {
        int ecx = B.fx_on_foe ? 112 : 42;
        int ecy = B.fx_on_foe ? 35 : 66;
        int r = (int)((1.0f - B.fx_t / 0.42f) * 16.0f) + 3;
        ring_circle(B_band, ecx, ecy, r, EL_COLORS[B.fx_el]);
        ring_circle(B_band, ecx, ecy, r > 3 ? r - 3 : 1, P_WHITE);
    }

    /* Player Card */
    draw_box(B_band, 63, 56, 70, 24, P_NIGHT, EL_COLORS[mon_sp_elem(pm->sp)]);
    char pn[16];
    snprintf(pn, sizeof(pn), "%.7s L%d", mon_sp_name(pm->sp), pm->lv);
    draw_text(B_band, pn, 66, 58, P_WHITE, 1);
    for (int i = 0; i < B.my_n; i++) {
        uint8_t dc = (B.my[i].hp > 0) ? (i == B.my_cur ? P_GOLD : P_HP) : P_DGREY;
        fill_circle(B_band, 69 + i * 7, 68, 2, dc);
    }
    draw_bar(B_band, 66, 72, 64, 4, (float)pm->hp / (float)(pmax > 0 ? pmax : 1),
             hp_color(pm->hp, pmax), P_DGREY);
    uint16_t xpn = mon_xp_next(pm->lv);
    draw_bar(B_band, 66, 77, 64, 2, (float)pm->xp / (float)(xpn > 0 ? xpn : 1), P_XP, P_DGREY);

    if (B.pop_t > 0 && B.pop[0])
        draw_label(B_band, B.pop, 88, B.pop_col, 1);

    /* 3 Big Bottom Buttons */
    if (B.stage == BST_DONE) {
        draw_btn(B_band, 42, 102, 71, 20, P_LEAF_DK, P_GOLD, "OK!", P_WHITE);
    } else if (B.stage == BST_WAIT_P2) {
        draw_btn(B_band, 34, 102, 87, 20, P_PANEL, P_TEAL_HI, "WAIT P2...", P_TEAL_HI);
    } else if (B.stage == BST_CMD) {
        float eff = elem_eff(mon_sp_elem(pm->sp), mon_sp_elem(fm->sp));
        draw_btn(B_band, 22, 100, 34, 23, P_FIRE_DK, eff > 1.2f ? P_GOLD : P_FIRE_HI,
                 eff > 1.2f ? "HIT!" : "HIT", eff > 1.2f ? P_GOLD : P_WHITE);

        if (B.type == BTYPE_WILD) {
            char pct[8];
            snprintf(pct, sizeof(pct), "%d%%", battle_catch_pct());
            draw_btn2(B_band, 59, 100, 37, 23, P_AQUA_DK, P_CRYSTAL, "CATCH", P_WHITE, pct, P_GOLD);
        } else {
            bool healer = battle_is_healer(pm->sp);
            if (healer) draw_btn(B_band, 59, 100, 37, 23, P_LEAF_DK, P_LEAF_HI, "HEAL", P_WHITE);
            else if (B.my_cd > 0) draw_btn(B_band, 59, 100, 37, 23, P_DGREY, P_GREY, "WAIT", P_GREY);
            else draw_btn(B_band, 59, 100, 37, 23, P_SHAD_DK, P_SHAD_HI, "POWER", P_GOLD);
        }

        if (B.type == BTYPE_WILD || B.type == BTYPE_NPC)
            draw_btn(B_band, 99, 100, 34, 23, P_PANEL_HI, P_GREY, "RUN", P_CREAM);
        else
            draw_btn(B_band, 99, 100, 34, 23, P_TEAL, P_AQUA_HI, "SWAP", P_INK);
    } else if (B.stage == BST_SWITCH) {
        const int bx[3] = { 22, 59, 99 };
        const int bw[3] = { 34, 37, 34 };
        for (int i = 0; i < 3; i++) {
            if (i < B.my_n) {
                char n1[12], n2[12];
                snprintf(n1, sizeof(n1), "%.5s", mon_sp_name(B.my[i].sp));
                snprintf(n2, sizeof(n2), "HP%d", B.my[i].hp);
                uint8_t ec = (B.my[i].hp <= 0) ? P_DGREY : (i == B.my_cur ? P_GOLD : EL_COLORS[mon_sp_elem(B.my[i].sp)]);
                draw_btn2(B_band, bx[i], 101, bw[i], 22, P_NIGHT, ec, n1,
                          B.my[i].hp <= 0 ? P_DGREY : P_WHITE, n2, B.my[i].hp <= 0 ? P_DGREY : P_CREAM);
            } else {
                draw_btn(B_band, bx[i], 101, bw[i], 22, P_NIGHT, P_DGREY, "---", P_DGREY);
            }
        }
    }
}

/* --- 7. 1-Tap Team Picker (supports all 64 owned creatures!) --- */
static void draw_team(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "TEAM %u/%d", (unsigned)W.nmon, MAX_OWNED);
    draw_label(B, hdr, 12, P_GOLD, 1);
    draw_label(B, "TAP TO USE #1", 22, P_CREAM, 1);

    int base = W.team_scroll * 4;
    for (int r = 0; r < 4; r++) {
        int idx = base + r;
        int y = 33 + r * 19;
        if (idx >= W.nmon) {
            draw_box(B, 20, y, 115, 16, P_PANEL, P_DGREY);
            draw_text(B, "--- EMPTY ---", 38, y + 4, P_DGREY, 1);
            continue;
        }
        const mon_t *m = &W.box[idx];
        uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
        draw_box(B, 20, y, 115, 16, idx == 0 ? P_PANEL_HI : P_PANEL, idx == 0 ? P_GOLD : (idx < 3 ? ec : P_DGREY));
        fill_circle(B, 28, y + 8, 4, ec);
        char line[24];
        snprintf(line, sizeof(line), "%s%-7.7s L%d%s",
                 idx == 0 ? "#1 " : "   ", mon_sp_name(m->sp), m->lv, m->won_pvp ? "+" : "");
        draw_text(B, line, 34, y + 4, m->won_pvp ? P_GOLD : P_WHITE, 1);
    }

    draw_btn(B, 28, 113, 28, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
    draw_btn(B, 59, 113, 37, 15, P_LEAF_DK, P_GOLD, "DONE", P_WHITE);
    draw_btn(B, 99, 113, 28, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
}

/* --- 8. Streamlined 1-Tap P2 / 2-Tap P1 Monster-Betting Flow --- */
static void draw_wager(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);

    if (W.mp.wager_stage == WAGER_PICK) {
        if (W.mp.peer_in_lobby && W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            char hdr[20];
            snprintf(hdr, sizeof(hdr), "WIN %.7s", mon_sp_name(W.mp.peer_bet_mon.sp));
            draw_label(B, hdr, 14, P_GOLD, 1);
            draw_label(B, "TAP 1 TO BET:", 23, P_FIRE_HI, 1);
        } else if (W.mp.peer_in_lobby) {
            draw_label(B, "FUN FIGHT!", 14, P_AQUA_HI, 1);
            draw_label(B, "TAP 1 OR FUN:", 23, P_CREAM, 1);
        } else {
            draw_label(B, "BET WHICH?", 14, P_GOLD, 1);
            draw_label(B, "LOSER GIVES IT", 23, P_FIRE_HI, 1);
        }

        int base = W.wager_scroll * 3;
        for (int r = 0; r < 3; r++) {
            int idx = base + r;
            int y = 33 + r * 19;
            if (idx >= W.nmon) {
                draw_box(B, 22, y, 111, 16, P_PANEL, P_DGREY);
                continue;
            }
            const mon_t *m = &W.box[idx];
            uint8_t ec = EL_COLORS[mon_sp_elem(m->sp)];
            draw_box(B, 22, y, 111, 16, P_PANEL, ec);
            fill_circle(B, 30, y + 8, 4, ec);
            char lbl[24];
            snprintf(lbl, sizeof(lbl), "%-7.7s L%d", mon_sp_name(m->sp), m->lv);
            draw_text(B, lbl, 39, y + 4, P_WHITE, 1);
        }
        draw_btn(B, 28, 92, 99, 15, P_TEAL, P_AQUA_HI, "FOR FUN", P_INK);
        draw_btn(B, 30, 111, 26, 15, P_PANEL, P_PANEL_EDGE, "<", P_GOLD);
        draw_btn(B, 59, 111, 37, 15, P_FIRE_DK, P_RED, "NO", P_WHITE);
        draw_btn(B, 99, 111, 26, 15, P_PANEL, P_PANEL_EDGE, ">", P_GOLD);
    } else {
        draw_label(B, "THE DEAL", 13, P_GOLD, 1);

        bool my_has = (W.mp.my_bet_slot >= 0 && W.mp.my_bet_slot < W.nmon);
        draw_box(B, 17, 28, 58, 57, P_PANEL, W.mp.my_accepted ? P_HP : P_FIRE_HI);
        draw_text(B, "U LOSE", 28, 30, P_FIRE_HI, 1);
        if (my_has) {
            const mon_t *mb = &W.box[W.mp.my_bet_slot];
            blit_img(B, mons_sprite(mb->sp), 16, 16, 38, 39, 1, false, 0);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(mb->sp));
            snprintf(lv, sizeof(lv), "LV %d", mb->lv);
            draw_text(B, mn, 24, 57, EL_COLORS[mon_sp_elem(mb->sp)], 1);
            draw_text(B, lv, 32, 66, P_WHITE, 1);
        } else {
            draw_text(B, "SAFE!", 30, 50, P_AQUA_HI, 1);
        }
        if (W.mp.my_accepted) draw_text(B, "READY!", 28, 75, P_HP, 1);

        draw_box(B, 79, 28, 58, 57, P_PANEL, W.mp.peer_accepted ? P_HP : P_GOLD);
        draw_text(B, "U WIN!", 90, 30, P_GOLD, 1);
        if (!W.mp.peer_in_lobby) {
            draw_text(B, "WAIT", 96, 48, P_GREY, 1);
            draw_text(B, "P2...", 93, 59, P_GREY, 1);
        } else if (W.mp.peer_has_bet && W.mp.peer_bet_mon.used) {
            const mon_t *pb = &W.mp.peer_bet_mon;
            blit_img(B, mons_sprite(pb->sp), 16, 16, 100, 39, 1, false, 0);
            char mn[12], lv[10];
            snprintf(mn, sizeof(mn), "%.7s", mon_sp_name(pb->sp));
            snprintf(lv, sizeof(lv), "LV %d", pb->lv);
            draw_text(B, mn, 86, 57, EL_COLORS[mon_sp_elem(pb->sp)], 1);
            draw_text(B, lv, 94, 66, P_WHITE, 1);
        } else {
            draw_text(B, "FUN!", 96, 50, P_AQUA_HI, 1);
        }
        if (W.mp.peer_accepted) draw_text(B, "READY!", 90, 75, P_HP, 1);

        const char *acc_lbl = W.mp.my_accepted ? "WAIT P2..." :
                              (W.mp.peer_in_lobby ? "GO!" : "WAIT P2...");
        uint8_t acc_bg = W.mp.my_accepted ? P_TEAL : (W.mp.peer_in_lobby ? P_LEAF_DK : P_DGREY);
        draw_btn(B, 28, 90, 99, 17, acc_bg, P_GOLD, acc_lbl, P_WHITE);
        draw_btn(B, 30, 111, 45, 16, P_PANEL, P_PANEL_EDGE, "CHANGE", P_CREAM);
        draw_btn(B, 79, 111, 45, 16, P_FIRE_DK, P_RED, "NO", P_WHITE);
    }
}

/* --- 9. Simple Bluetooth Screen --- */
static void draw_bt(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_NIGHT);
    draw_label(B, "2P LINK", 12, P_GOLD, 1);
    draw_label(B, mp_state_name(), 22, W.mp.linked ? P_TEAL_HI : P_CREAM, 1);

    const char *rows[4] = { "AUTO", "HOST", "JOIN", "OFF" };
    for (int i = 0; i < 4; i++) {
        bool active = (i == 0 && W.mp.state == PLAT_MP_AUTO) ||
                      (i == 1 && (W.mp.state == PLAT_MP_HOSTING || (W.mp.linked && W.mp.is_host))) ||
                      (i == 2 && (W.mp.state == PLAT_MP_SCANNING || (W.mp.linked && !W.mp.is_host))) ||
                      (i == 3 && W.mp.state == PLAT_MP_OFF);
        draw_btn(B, LC - BIG_BW / 2, BIG_Y0 + i * BIG_DY, BIG_BW, BIG_BH,
                 active ? P_TEAL : P_PANEL, active ? P_GOLD : P_PANEL_EDGE,
                 rows[i], active ? P_INK : P_WHITE);
    }
    const char *snd = (W.sound == 0) ? "SND:OFF" : (W.sound == 1 ? "SND:LOW" : "SND:ON");
    draw_btn(B, 28, 108, 47, 16, P_PANEL, P_PANEL_EDGE, snd, P_CREAM);
    draw_btn(B, 79, 108, 47, 16, P_LEAF_DK, P_GOLD, "BACK", P_WHITE);
}

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) { fill_rect(B, 0, 0, LW, LH, P_BG); return; }

    switch (W.mode) {
    case MODE_STARTER: draw_starter(B); break;
    case MODE_FIELD:   draw_field(B); break;
    case MODE_BATTLE:  draw_battle(B); break;
    case MODE_MAP:     draw_map(B); break;
    case MODE_DEX:     draw_dex(B); break;
    case MODE_MENU:    draw_menu(B); break;
    case MODE_TEAM:    draw_team(B); break;
    case MODE_WAGER:   draw_wager(B); break;
    case MODE_BT:      draw_bt(B); break;
    default:           fill_rect(B, 0, 0, LW, LH, P_BG); break;
    }

    if (W.banner_t > 0 && W.mode == MODE_FIELD) {
        if (W.banner_b[0]) {
            draw_box(B, 24, 58, 107, 26, P_NIGHT, P_GOLD);
            draw_label(B, W.banner_a, 61, P_GOLD, 1);
            draw_label(B, W.banner_b, 71, P_WHITE, 1);
        } else {
            draw_box(B, 36, 62, 83, 18, P_NIGHT, P_GOLD);
            draw_label(B, W.banner_a, 67, P_GOLD, 1);
        }
    }
}

// Crypt Rush 155x155 circular AMOLED renderer — classic vivid arcade dungeon art & detailed hero sprites!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static struct {
    int  cam_x, cam_y;
    bool blink;
    int  flicker;
} D;

void draw_prepare(void)
{
    int sx = 0, sy = 0;
    if (G.shake_t > 0) {
        sx = ((int)(G.t * 97.0f) & 1) ? 2 : -2;
        sy = ((int)(G.t * 83.0f) & 1) ? -1 : 1;
    }
    D.cam_x = (int)floorf(G.cam_x + 0.5f) - LC + sx;
    D.cam_y = (int)floorf(G.cam_y + 0.5f) - LC + sy;
    D.blink = ((int)(G.t * 4.0f) & 1) != 0;
    D.flicker = (int)(G.t * 10.0f) & 3;
}

static void theme_colors(uint8_t theme, uint8_t *fl_dk, uint8_t *fl_lt, uint8_t *wl_dk, uint8_t *wl_mid, uint8_t *wl_lt)
{
    switch (theme & 3) {
    case 0: /* Classic Arcade Cobalt-Stone Dungeon */
        *fl_dk = P_STONE_DK; *fl_lt = P_STONE;   *wl_dk = P_WALL_DK;  *wl_mid = P_WALL;  *wl_lt = P_WALL_LT;  break;
    case 1: /* Golden Sandstone & Emerald Catacomb */
        *fl_dk = P_MOSS_DK;  *fl_lt = P_MOSS;    *wl_dk = P_SAND_DK;  *wl_mid = P_SAND;  *wl_lt = P_SAND_LT;  break;
    case 2: /* Vivid Crimson Brick & Lava Foundry */
        *fl_dk = P_LAVA_DK;  *fl_lt = P_STONE_DK;*wl_dk = P_BRICK_DK; *wl_mid = P_BRICK; *wl_lt = P_BRICK_LT; break;
    default:/* Royal Turquoise & Amethyst Citadel */
        *fl_dk = P_OBSID_DK; *fl_lt = P_OBSID;   *wl_dk = P_CITE_DK;  *wl_mid = P_CITE;  *wl_lt = P_OBSID_LT; break;
    }
}

/* Helper: draw a 16x16 pixel-art sprite grid with horizontal flip & scale (1x in-game, 2x on Hero Select!) */
static void blit_16x16(const band_t *B, int cx, int cy, const char rows[16][17],
                       const uint8_t cmap[128], bool flip_x, int scale, bool flash_white)
{
    int x0 = cx - 8 * scale;
    int y0 = cy - 8 * scale;
    if (y0 + 16 * scale <= B->y0 || y0 >= B->y1) return;
    for (int ry = 0; ry < 16; ry++) {
        int py = y0 + ry * scale;
        if (py + scale <= B->y0 || py >= B->y1) continue;
        for (int rx = 0; rx < 16; rx++) {
            int sx_i = flip_x ? (15 - rx) : rx;
            unsigned char ch = (unsigned char)rows[ry][sx_i];
            if (ch == '.' || ch == ' ') continue;
            uint8_t col = flash_white ? P_WHITE : cmap[ch & 127];
            if (scale == 1) put_px(B, x0 + rx, py, col);
            else fill_rect(B, x0 + rx * scale, py, scale, scale, col);
        }
    }
}

/* === 4 HANDCRAFTED 16x16 CLASSIC ARCADE HERO SPRITES ===
 * Color legend:
 *   K = P_INK (outline)   M = Class Primary (Red/Green/Blue/Gold)   D = Class Shadow
 *   A = Armor Plate/Trim  T = Armor Highlight/Trim                  W = Weapon Blade/Orb
 *   S = P_SKIN            s = P_SKIN_DK     E = Eyes / Visor        G = Gold Buckle/Crown
 *   H = Pure White Gleam  B = Boot / Leather */

/* 1. KNIGHT — Crimson Warrior: plumed steel helm, fiery red cape, kite shield & broadsword */
static const char SPR_KNIGHT[2][16][17] = {
    {
        ".....KKK........",
        "....KMMMK....K..",
        "...KKMMKK...KWK.",
        "..KAAHHAAK..KHK.",
        "..KAKKKKAK..KWK.",
        "..KAKEEKAK..KWK.",
        "..KKAAAAKK.KKGK.",
        ".KGGMMMMGGKKBK..",
        "KGHHKMMKAAK.K...",
        "KGAAKMMKAAK.....",
        "KGAGKGGKAAK.....",
        ".KGGKMMKDK......",
        "..KKKDDKK.......",
        "...KAK.KAK......",
        "...KBK.KBK......",
        "...KKK.KKK......",
    },
    {
        ".....KKK........",
        "...KKMMMK....K..",
        "..KKKMMKK...KWK.",
        "..KAAHHAAK..KHK.",
        "..KAKKKKAK..KWK.",
        "..KAKEEKAK..KWK.",
        "..KKAAAAKK.KKGK.",
        ".KGGMMMMGGKKBK..",
        "KGHHKMMKAAK.K...",
        "KGAAKMMKAAK.....",
        "KGAGKGGKAAK.....",
        ".KGGKMMKDK......",
        "..KKKDDKK.......",
        "..KAK...KAK.....",
        "..KBK...KBK.....",
        "..KKK...KKK.....",
    },
};

/* 2. RANGER — Emerald Elf Marksman: hooded forest cloak, quiver, feather & recurve bow */
static const char SPR_RANGER[2][16][17] = {
    {
        "....KKKKK.......",
        "...KMMMMMK......",
        "..KGGMMMMMK.....",
        ".KGGKSSSSMK..KK.",
        "..KKKSEESMK.KWWK",
        "...KKSssSMKKW.HK",
        "..KBBKGGKMMKW.WK",
        ".KBKMMMMMMKKHWWK",
        ".K.KMMGGMMKKW.WK",
        "...KMMBBMMK.K.HK",
        "...KDDDDDDK.KWWK",
        "...KMKKKMKK..KK.",
        "...KDK.KDK......",
        "...KBK.KBK......",
        "...KBK.KBK......",
        "...KKK.KKK......",
    },
    {
        "....KKKKK.......",
        "...KMMMMMK......",
        "..KGGMMMMMK.....",
        ".KGGKSSSSMK..KK.",
        "..KKKSEESMK.KWWK",
        "...KKSssSMKKW.HK",
        "..KBBKGGKMMKW.WK",
        ".KBKMMMMMMKKHWWK",
        ".K.KMMGGMMKKW.WK",
        "...KMMBBMMK.K.HK",
        "...KDDDDDDK.KWWK",
        "...KMKKKMKK..KK.",
        "..KDK...KDK.....",
        "..KBK...KBK.....",
        "..KBK...KBK.....",
        "..KKK...KKK.....",
    },
};

/* 3. MAGE — Royal-Blue Wizard: tall bent star hat, glowing eyes, white beard & crystal orb staff */
static const char SPR_MAGE[2][16][17] = {
    {
        ".......KKK......",
        ".....KKMMMK..KK.",
        "....KMMGMMK.KWWK",
        "...KMMMMMMKKWHWK",
        "..KKGGGGGGK.KWWK",
        ".KMMMMMMMMKK.KBK",
        "..KKKSSSKKK..KBK",
        "...KSEESK...KKBK",
        "...KHHHHK..KMBK.",
        "..KMMHHMMKKMBK..",
        "..KMMGGMMMK.K...",
        "..KMMMMMMMK.....",
        "..KDDDDDDDK.....",
        "..KMGGGGGMK.....",
        "...KBK.KBK......",
        "...KKK.KKK......",
    },
    {
        "......KKK.......",
        ".....KMMMMK..KK.",
        "....KMMGMMK.KWHK",
        "...KMMMMMMKKWWWK",
        "..KKGGGGGGK.KWHK",
        ".KMMMMMMMMKK.KBK",
        "..KKKSSSKKK..KBK",
        "...KSEESK...KKBK",
        "...KHHHHK..KMBK.",
        "..KMMHHMMKKMBK..",
        "..KMMGGMMMK.K...",
        "..KMMMMMMMK.....",
        "..KDDDDDDDK.....",
        "..KMGGGGGMK.....",
        "..KBK...KBK.....",
        "..KKK...KKK.....",
    },
};

/* 4. CLERIC — Golden Valkyrie Paladin: winged helm, ivory/gold plate, cyan cape & radiant war-mace */
static const char SPR_CLERIC[2][16][17] = {
    {
        ".KK..KKKK..KK...",
        "KHHKKGGGGKKHHK..",
        ".KHHKGGGGKHHKK..",
        "..KKKSSSSKKK.KWK",
        "...KKSEESKK.KWHK",
        "...KKSssSKK.KWK.",
        "..KGGHHHHGGKKBK.",
        ".KDDKHHGGHHKKK..",
        "KDDGKGGGGHGK....",
        "KDDGKHHHHHGK....",
        ".KDDKGGGGGGK....",
        "..KKKHHHHKK.....",
        "...KAK.KAK......",
        "...KGK.KGK......",
        "...KBK.KBK......",
        "...KKK.KKK......",
    },
    {
        ".KK..KKKK..KK...",
        "KHHKKGGGGKKHHK..",
        ".KHHKGGGGKHHKK..",
        "..KKKSSSSKKK.KWK",
        "...KKSEESKK.KWHK",
        "...KKSssSKK.KWK.",
        "..KGGHHHHGGKKBK.",
        ".KDDKHHGGHHKKK..",
        "KDDGKGGGGHGK....",
        "KDDGKHHHHHGK....",
        ".KDDKGGGGGGK....",
        "..KKKHHHHKK.....",
        "..KAK...KAK.....",
        "..KGK...KGK.....",
        "..KBK...KBK.....",
        "..KKK...KKK.....",
    },
};

static void draw_hero_sprite(const band_t *B, int sx, int sy, uint8_t cls, uint8_t wep, uint8_t arm,
                             float fx, float fy, float anim, bool hit, bool shield, bool alive,
                             bool is_p2, int scale)
{
    (void)fy;
    if (sy + 14 * scale < B->y0 || sy - 14 * scale >= B->y1) return;

    if (!alive) {
        /* Classic Glowing Tombstone (stand near 1.5s to revive in Co-Op!) */
        draw_box(B, sx - 5, sy - 6, 10, 11, P_SILVER, P_INK);
        fill_rect(B, sx - 3, sy - 4, 6, 1, P_WHITE);
        fill_rect(B, sx - 1, sy - 3, 2, 5, P_CYAN);
        fill_rect(B, sx - 3, sy - 1, 6, 1, P_CYAN);
        if (D.blink) draw_ring(B, sx, sy, 9, P_GREEN);
        return;
    }

    const weapon_def_t *wd = loot_weapon(cls, wep);
    const armor_def_t  *ad = loot_armor(cls, arm);

    /* Subtle dark ground shadow */
    fill_rect(B, sx - 5 * scale, sy + 6 * scale, 10 * scale, 2 * scale, P_INK);

    /* Build vivid classic arcade class color map (Armor tier adds metallic gleam & mythic trim!) */
    uint8_t cm[128];
    memset(cm, P_INK, sizeof(cm));
    cm['K'] = P_INK;
    cm['S'] = P_SKIN;
    cm['s'] = P_SKIN_DK;
    cm['H'] = P_WHITE;
    cm['B'] = P_BROWN;
    cm['G'] = (arm >= 3) ? P_CYAN : P_GOLD; /* Mythic Tier 4 armor trims shine Diamond-Cyan! */
    cm['W'] = wd->col;
    cm['A'] = ad->col;
    cm['E'] = P_INK;

    const char (*spr)[16][17] = SPR_KNIGHT;
    if (cls == CLS_KNIGHT) {
        spr = SPR_KNIGHT;
        cm['M'] = P_RED;
        cm['D'] = P_RED_DK;
        cm['E'] = P_CYAN;
    } else if (cls == CLS_RANGER) {
        spr = SPR_RANGER;
        cm['M'] = P_GREEN;
        cm['D'] = P_GREEN_DK;
        cm['E'] = P_INK;
    } else if (cls == CLS_MAGE) {
        spr = SPR_MAGE;
        cm['M'] = P_BLUE;
        cm['D'] = P_BLUE_DK;
        cm['E'] = P_CYAN;
    } else { /* CLERIC — Valkyrie Gold & White + Cyan Cape */
        spr = SPR_CLERIC;
        cm['M'] = P_GOLD;
        cm['D'] = P_TEAL;
        cm['E'] = P_INK;
    }

    int frame = ((int)anim) & 1;
    bool flip = (fx < -0.15f);
    blit_16x16(B, sx, sy, spr[frame], cm, flip, scale, hit);

    /* Mythic Tier 3+ Armor Subtle Sparkle Glint */
    if (arm >= 2 && D.blink && scale == 1) {
        put_px(B, sx + (flip ? -6 : 6), sy - 6, arm >= 3 ? P_CYAN : P_GOLD);
    }

    /* Active Aegis Shield Aura */
    if (shield) draw_ring(B, sx, sy, 9 * scale, D.blink ? P_CYAN : P_WHITE);

    /* Crisp P2 badge in 2P Co-Op */
    if (is_p2 && scale == 1) draw_text(B, "P2", sx - 5, sy - 16, P_CYAN, 1);
}

static void draw_dungeon_tile(const band_t *B, int tx, int ty, int sx, int sy,
                              uint8_t fl_dk, uint8_t fl_lt, uint8_t wl_dk, uint8_t wl_mid, uint8_t wl_lt)
{
    uint8_t t = G.tiles[ty][tx];

    if (t == T_WALL || t == T_TORCH_WALL) {
        /* Classic 3D Arcade Dungeon Masonry Brick Block */
        fill_rect(B, sx, sy, TILE_PX, TILE_PX, wl_mid);
        fill_rect(B, sx, sy, TILE_PX, 2, wl_lt);                   /* bright top stone bevel */
        fill_rect(B, sx, sy, 1, TILE_PX, wl_lt);                   /* left edge bevel */
        fill_rect(B, sx, sy + TILE_PX - 2, TILE_PX, 2, wl_dk);     /* deep bottom shadow */
        fill_rect(B, sx + TILE_PX - 1, sy, 1, TILE_PX, wl_dk);     /* right edge shadow */
        fill_rect(B, sx + 1, sy + 5, TILE_PX - 2, 1, wl_dk);       /* horizontal mortar seam */
        fill_rect(B, sx + 6, sy + 2, 1, 3, wl_dk);                 /* upper brick joint */
        fill_rect(B, sx + 3, sy + 6, 1, 4, wl_dk);                 /* lower brick joint */
        fill_rect(B, sx + 9, sy + 6, 1, 4, wl_dk);
        if (t == T_TORCH_WALL) {
            /* Blazing wall sconce torch! */
            fill_rect(B, sx + 5, sy + 5, 2, 5, P_BROWN_DK);
            fill_rect(B, sx + 4, sy + 4, 4, 2, P_GOLD_DK);
            uint8_t fc = (D.flicker & 1) ? P_GOLD : P_ORANGE;
            fill_rect(B, sx + 4, sy + 2, 4, 3, fc);
            fill_rect(B, sx + 5, sy + 1 + (D.flicker & 1), 2, 2, P_WHITE);
        }
        return;
    }
    if (t == T_CRACKED) {
        fill_rect(B, sx, sy, TILE_PX, TILE_PX, wl_mid);
        fill_rect(B, sx, sy, TILE_PX, 2, wl_lt);
        fill_rect(B, sx, sy + TILE_PX - 2, TILE_PX, 2, wl_dk);
        draw_line(B, sx + 2, sy + 2, sx + 9, sy + 9, P_INK);
        draw_line(B, sx + 9, sy + 2, sx + 3, sy + 10, P_INK);
        if (D.blink) put_px(B, sx + 6, sy + 5, P_GOLD);
        return;
    }
    if (t == T_DOOR) {
        /* Classic Arcade Locked Golden-Bronze Iron Gate */
        fill_rect(B, sx, sy, TILE_PX, TILE_PX, P_BROWN_DK);
        draw_box(B, sx + 1, sy + 1, TILE_PX - 2, TILE_PX - 2, P_BROWN, P_GOLD_DK);
        fill_rect(B, sx + 3, sy + 1, 1, TILE_PX - 2, P_INK);
        fill_rect(B, sx + 8, sy + 1, 1, TILE_PX - 2, P_INK);
        draw_box(B, sx + 4, sy + 4, 4, 4, P_GOLD, P_INK);
        put_px(B, sx + 5, sy + 5, P_INK); /* keyhole */
        return;
    }

    /* High-Contrast Dark Flagstone Floor (subtle stone seam, zero noisy checkerboard!) */
    fill_rect(B, sx, sy, TILE_PX, TILE_PX, fl_dk);
    fill_rect(B, sx + 1, sy + 1, TILE_PX - 2, TILE_PX - 2, fl_lt);
    put_px(B, sx + 1, sy + 1, fl_dk);
    put_px(B, sx + TILE_PX - 2, sy + TILE_PX - 2, fl_dk);
    if (((tx * 5 + ty * 7) & 3) == 0) {
        put_px(B, sx + 4, sy + 5, fl_dk);
        put_px(B, sx + 5, sy + 6, fl_dk);
    }

    switch (t) {
    case T_CHEST:
    case T_GOLD_CHEST: {
        bool gd = (t == T_GOLD_CHEST);
        draw_box(B, sx + 1, sy + 2, 10, 8, gd ? P_GOLD : P_BROWN, P_INK);
        fill_rect(B, sx + 2, sy + 3, 8, 2, gd ? P_WHITE : P_ORANGE);
        fill_rect(B, sx + 1, sy + 5, 10, 1, P_INK);
        fill_rect(B, sx + 2, sy + 6, 8, 3, gd ? P_GOLD_DK : P_BROWN_DK);
        fill_rect(B, sx + 5, sy + 4, 2, 3, gd ? P_CYAN : P_GOLD);
        if (D.blink) put_px(B, sx + 9, sy + 1, P_WHITE);
        break;
    }
    case T_EXIT_LOCKED:
        draw_box(B, sx + 1, sy + 1, 10, 10, P_DGREY, P_RED);
        fill_rect(B, sx + 2, sy + 3, 8, 2, P_INK);
        fill_rect(B, sx + 3, sy + 6, 6, 2, P_INK);
        draw_line(B, sx + 2, sy + 2, sx + 9, sy + 9, P_RED);
        break;
    case T_EXIT_OPEN:
        /* Iconic Arcade Glowing Exit Portal Stairs */
        draw_box(B, sx + 1, sy + 1, 10, 10, P_INK, D.blink ? P_GOLD : P_CYAN);
        fill_rect(B, sx + 2, sy + 2, 8, 2, P_WHITE);
        fill_rect(B, sx + 3, sy + 5, 6, 2, P_CYAN);
        fill_rect(B, sx + 4, sy + 8, 4, 2, P_BLUE);
        break;
    case T_SPIKES:
        if (G.spikes_up) {
            fill_rect(B, sx + 2, sy + 2, 2, 3, P_WHITE);
            fill_rect(B, sx + 8, sy + 2, 2, 3, P_WHITE);
            fill_rect(B, sx + 5, sy + 6, 2, 4, P_RED);
        } else {
            put_px(B, sx + 3, sy + 3, P_INK); put_px(B, sx + 8, sy + 3, P_INK);
            put_px(B, sx + 5, sy + 8, P_INK);
        }
        break;
    case T_LAVA:
        fill_rect(B, sx, sy, TILE_PX, TILE_PX, P_LAVA);
        fill_rect(B, sx + 1 + (D.flicker & 2), sy + 2, 5, 3, P_LAVA_LT);
        fill_rect(B, sx + 6, sy + 7, 4, 2, P_GOLD);
        break;
    case T_KEY:
        /* Sparkling Brass Arcade Key */
        draw_box(B, sx + 2, sy + 2, 5, 5, P_GOLD, P_INK);
        put_px(B, sx + 4, sy + 4, fl_lt);
        fill_rect(B, sx + 6, sy + 4, 5, 2, P_GOLD);
        fill_rect(B, sx + 9, sy + 6, 2, 3, P_GOLD);
        put_px(B, sx + 3, sy + 3, P_WHITE);
        break;
    case T_FOOD:
        /* Iconic Arcade Roast Turkey Drumstick! */
        fill_rect(B, sx + 1, sy + 4, 7, 5, P_ORANGE);
        fill_rect(B, sx + 2, sy + 3, 5, 2, P_BROWN);
        fill_rect(B, sx + 3, sy + 5, 3, 2, P_GOLD);
        fill_rect(B, sx + 8, sy + 5, 3, 2, P_WHITE);
        break;
    case T_POTION:
        /* Classic Glowing Magic Potion Flask */
        fill_rect(B, sx + 4, sy + 1, 4, 2, P_GOLD);
        draw_box(B, sx + 2, sy + 3, 8, 7, P_CYAN, P_INK);
        fill_rect(B, sx + 3, sy + 4, 2, 3, P_WHITE);
        break;
    case T_GOLD:
        /* Gleaming Treasure Bag / Coins */
        draw_circle(B, sx + 6, sy + 6, 4, P_GOLD);
        draw_ring(B, sx + 6, sy + 6, 4, P_GOLD_DK);
        fill_rect(B, sx + 5, sy + 4, 2, 2, P_WHITE);
        break;
    case T_BARREL:
        draw_box(B, sx + 2, sy + 1, 8, 10, P_RED, P_INK);
        fill_rect(B, sx + 2, sy + 3, 8, 1, P_GOLD);
        fill_rect(B, sx + 2, sy + 8, 8, 1, P_GOLD);
        fill_rect(B, sx + 4, sy + 5, 4, 2, P_LAVA_LT);
        break;
    default: break;
    }
}

static void draw_spawner(const band_t *B, const spawner_t *s)
{
    int sx = (int)s->x - D.cam_x, sy = (int)s->y - D.cam_y;
    if (sx < -14 || sx > LW + 14 || sy < B->y0 - 14 || sy > B->y1 + 14) return;
    bool fl = s->hit_t > 0;
    /* Classic Arcade Skull Pile / Runic Monster Generator! */
    uint8_t rim = fl ? P_WHITE : (G.theme == 1 ? P_GREEN : (G.theme == 2 ? P_LAVA : P_PURPLE));
    draw_box(B, sx - 6, sy - 6, 12, 12, P_INK, rim);
    /* Pile of glowing skulls inside generator */
    draw_circle(B, sx - 2, sy + 2, 3, fl ? P_WHITE : P_CREAM);
    draw_circle(B, sx + 2, sy + 2, 3, fl ? P_WHITE : P_CREAM);
    draw_circle(B, sx, sy - 2, 3, fl ? P_WHITE : P_WHITE);
    put_px(B, sx - 1, sy - 2, P_RED);
    put_px(B, sx + 1, sy - 2, P_RED);
    if (s->hp < s->max_hp) {
        int bw = (s->hp * 10) / (s->max_hp > 0 ? s->max_hp : 1);
        fill_rect(B, sx - 5, sy - 9, 10, 2, P_INK);
        fill_rect(B, sx - 5, sy - 9, bw, 2, P_GOLD);
    }
}

static void draw_enemy(const band_t *B, const enemy_t *e)
{
    int sx = (int)e->x - D.cam_x, sy = (int)e->y - D.cam_y;
    if (sx < -10 || sx > LW + 10 || sy < B->y0 - 10 || sy > B->y1 + 10) return;
    int bob = ((int)e->anim & 1) ? -1 : 0;
    bool fl = e->hit_t > 0;
    fill_rect(B, sx - 4, sy + 4, 8, 2, P_INK);

    switch (e->kind) {
    case EN_GOBLIN: /* Classic Arcade Horned Orange-Red Grunt with Club! */
        draw_box(B, sx - 4, sy - 5 + bob, 8, 8, fl ? P_WHITE : P_ORANGE, P_INK);
        fill_rect(B, sx - 4, sy - 7 + bob, 2, 2, P_CREAM); /* horns */
        fill_rect(B, sx + 2, sy - 7 + bob, 2, 2, P_CREAM);
        fill_rect(B, sx - 2, sy - 3 + bob, 2, 2, P_RED);
        fill_rect(B, sx + 1, sy - 3 + bob, 2, 2, P_RED);
        fill_rect(B, sx + 4, sy - 4 + bob, 2, 6, P_BROWN); /* club */
        break;
    case EN_SKELETON: /* Crisp Bone-White Skull & Ribcage */
        draw_box(B, sx - 4, sy - 6 + bob, 8, 5, fl ? P_WHITE : P_WHITE, P_INK);
        fill_rect(B, sx - 2, sy - 4 + bob, 2, 2, P_INK);
        fill_rect(B, sx + 1, sy - 4 + bob, 2, 2, P_INK);
        fill_rect(B, sx - 3, sy - 1 + bob, 6, 5, fl ? P_WHITE : P_CREAM);
        fill_rect(B, sx - 2, sy + 0 + bob, 4, 1, P_INK);
        fill_rect(B, sx - 2, sy + 2 + bob, 4, 1, P_INK);
        break;
    case EN_SLIME: /* Glossy Acid-Emerald Arcade Slime */
        draw_circle(B, sx, sy + bob, 5, fl ? P_WHITE : P_MOSS_LT);
        fill_rect(B, sx - 4, sy + 2 + bob, 8, 3, fl ? P_WHITE : P_GREEN_DK);
        put_px(B, sx - 2, sy - 2 + bob, P_WHITE);
        put_px(B, sx - 1, sy - 1 + bob, P_INK);
        put_px(B, sx + 2, sy - 1 + bob, P_INK);
        break;
    case EN_WRAITH: /* Iconic Arcade White-Cyan Floating Ghost! */
        draw_circle(B, sx, sy - 2 + bob, 5, fl ? P_WHITE : P_WHITE);
        fill_rect(B, sx - 4, sy + bob, 8, 4, fl ? P_WHITE : P_CYAN);
        put_px(B, sx - 3, sy + 4 + bob, P_CYAN);
        put_px(B, sx,     sy + 4 + bob, P_CYAN);
        put_px(B, sx + 3, sy + 4 + bob, P_CYAN);
        fill_rect(B, sx - 2, sy - 3 + bob, 2, 2, P_INK);
        fill_rect(B, sx + 1, sy - 3 + bob, 2, 2, P_INK);
        break;
    case EN_GOLEM: /* Armored Molten Bronze Juggernaut */
        draw_box(B, sx - 5, sy - 6 + bob, 10, 10, fl ? P_WHITE : P_GOLD_DK, P_INK);
        fill_rect(B, sx - 3, sy - 4 + bob, 6, 2, P_LAVA_LT);
        fill_rect(B, sx - 2, sy + 0 + bob, 4, 3, P_LAVA);
        break;
    default: /* Classic Hooded Death / Dark Knight with Glowing Eyes & Scythe! */
        draw_box(B, sx - 4, sy - 6 + bob, 8, 10, fl ? P_WHITE : P_INK, P_PURPLE);
        fill_rect(B, sx - 2, sy - 4 + bob, 2, 2, P_RED);
        fill_rect(B, sx + 1, sy - 4 + bob, 2, 2, P_RED);
        draw_line(B, sx + 4, sy - 6 + bob, sx + 5, sy + 4 + bob, P_SILVER);
        fill_rect(B, sx + 1, sy - 7 + bob, 5, 2, P_WHITE);
        break;
    }
    if (e->stun_t > 0) draw_ring(B, sx, sy - 7, 3, P_GOLD);
}

static void draw_boss(const band_t *B)
{
    const boss_t *b = &G.boss;
    if (!b->active || b->dead) return;
    int sx = (int)b->x - D.cam_x, sy = (int)b->y - D.cam_y;
    if (sx < -24 || sx > LW + 24 || sy < B->y0 - 24 || sy > B->y1 + 24) return;

    bool fl = b->hit_t > 0;
    draw_circle(B, sx, sy + 9, 11, P_INK);

    if (b->kind == BOSS_WARDEN) {
        /* Horned Skeleton King with Crimson Cape & Golden Crown */
        fill_rect(B, sx - 11, sy - 6, 22, 16, fl ? P_WHITE : P_RED_DK);
        draw_box(B, sx - 8, sy - 11, 16, 12, fl ? P_WHITE : P_WHITE, P_INK);
        fill_rect(B, sx - 11, sy - 13, 3, 4, P_CREAM); /* horns */
        fill_rect(B, sx + 8,  sy - 13, 3, 4, P_CREAM);
        fill_rect(B, sx - 5, sy - 7, 4, 3, P_RED);     /* glowing eyes */
        fill_rect(B, sx + 1, sy - 7, 4, 3, P_RED);
        fill_rect(B, sx - 6, sy + 1, 12, 8, fl ? P_WHITE : P_CREAM); /* ribcage */
        fill_rect(B, sx - 4, sy + 3, 8, 1, P_INK);
        fill_rect(B, sx - 4, sy + 6, 8, 1, P_INK);
        fill_rect(B, sx - 6, sy - 14, 12, 3, P_GOLD);  /* crown */
    } else if (b->kind == BOSS_HYDRA) {
        /* 3-Headed Emerald Spore Hydra */
        draw_circle(B, sx, sy + 2, 10, fl ? P_WHITE : P_GREEN_DK);
        draw_circle(B, sx - 8, sy - 6, 5, fl ? P_WHITE : P_GREEN);
        draw_circle(B, sx + 8, sy - 6, 5, fl ? P_WHITE : P_GREEN);
        draw_circle(B, sx,     sy - 9, 6, fl ? P_WHITE : P_MOSS_LT);
        put_px(B, sx - 9, sy - 7, P_GOLD); put_px(B, sx - 7, sy - 7, P_GOLD);
        put_px(B, sx + 7, sy - 7, P_GOLD); put_px(B, sx + 9, sy - 7, P_GOLD);
        fill_rect(B, sx - 3, sy - 10, 2, 2, P_RED);
        fill_rect(B, sx + 1, sy - 10, 2, 2, P_RED);
    } else if (b->kind == BOSS_TITAN) {
        /* Horned Molten Forge Demon Titan */
        draw_box(B, sx - 11, sy - 10, 22, 19, fl ? P_WHITE : P_BRICK, P_INK);
        fill_rect(B, sx - 12, sy - 14, 4, 5, P_GOLD);
        fill_rect(B, sx + 8,  sy - 14, 4, 5, P_GOLD);
        fill_rect(B, sx - 6, sy - 6, 4, 3, P_LAVA_LT);
        fill_rect(B, sx + 2, sy - 6, 4, 3, P_LAVA_LT);
        draw_circle(B, sx, sy + 3, 5, P_LAVA);
        draw_circle(B, sx, sy + 3, 2, P_WHITE);
    } else { /* ARCH-LICH */
        /* Floating Obsidian Necromancer Lord with Cyan Skull & Violet Robes */
        fill_rect(B, sx - 10, sy - 4, 20, 14, fl ? P_WHITE : P_PURPLE_DK);
        draw_box(B, sx - 7, sy - 11, 14, 11, fl ? P_WHITE : P_CYAN, P_INK);
        fill_rect(B, sx - 5, sy - 7, 3, 3, P_INK);
        fill_rect(B, sx + 2, sy - 7, 3, 3, P_INK);
        put_px(B, sx - 4, sy - 6, P_RED);
        put_px(B, sx + 3, sy - 6, P_RED);
        fill_rect(B, sx - 6, sy - 14, 3, 4, P_GOLD);
        fill_rect(B, sx - 1, sy - 15, 3, 5, P_GOLD);
        fill_rect(B, sx + 4, sy - 14, 3, 4, P_GOLD);
    }

    /* Orbiting Boss Shields / Arcane Orbs */
    uint8_t oc = (b->kind == BOSS_HYDRA) ? P_MOSS_LT : (b->kind == BOSS_TITAN ? P_GOLD : P_CYAN);
    for (int k = 0; k < 3; k++) {
        float a = b->orbit_a + k * 2.094f;
        int ox = sx + (int)(cosf(a) * 15.0f), oy = sy + (int)(sinf(a) * 15.0f);
        draw_circle(B, ox, oy, 2, oc);
        put_px(B, ox, oy, P_WHITE);
    }
}

static void draw_projectiles_and_fx(const band_t *B)
{
    for (int i = 0; i < MAX_PROJS; i++) {
        const proj_t *pr = &G.projs[i];
        if (!pr->active) continue;
        int sx = (int)pr->x - D.cam_x, sy = (int)pr->y - D.cam_y;
        if (sx < -6 || sx > LW + 6 || sy < B->y0 - 6 || sy > B->y1 + 6) continue;
        switch (pr->kind) {
        case PROJ_KNIGHT:
            draw_circle(B, sx, sy, 2 + (pr->tier >= 2 ? 1 : 0), pr->tier >= 3 ? P_ORANGE : P_GOLD);
            put_px(B, sx, sy, P_WHITE);
            break;
        case PROJ_ARROW:
            draw_line(B, sx - (int)(pr->vx * 0.03f), sy - (int)(pr->vy * 0.03f), sx, sy, pr->tier >= 2 ? P_GOLD : P_WHITE);
            put_px(B, sx, sy, P_GREEN);
            break;
        case PROJ_ARCANE:
            draw_circle(B, sx, sy, 2 + (pr->tier >= 2 ? 1 : 0), pr->tier >= 3 ? P_PINK : P_CYAN);
            put_px(B, sx, sy, P_WHITE);
            break;
        case PROJ_HOLY:
            draw_circle(B, sx, sy, 2 + (pr->tier >= 2 ? 1 : 0), P_GOLD);
            put_px(B, sx, sy, P_WHITE);
            break;
        case PROJ_ENEMY:
            draw_circle(B, sx, sy, 2, P_RED);
            put_px(B, sx, sy, P_LAVA_LT);
            break;
        default:
            draw_circle(B, sx, sy, 3, P_RED);
            draw_circle(B, sx, sy, 1, P_GOLD);
            break;
        }
    }

    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &G.fx[i];
        if (!f->active) continue;
        int sx = (int)f->x - D.cam_x, sy = (int)f->y - D.cam_y;
        if (f->kind == 0) {
            fill_rect(B, sx, sy, 2, 2, f->col);
        } else if (f->kind == 1) {
            draw_ring(B, sx, sy, (int)f->r, f->col);
        } else if (f->kind == 2) {
            int tw = text_width(f->text, 1);
            draw_text(B, f->text, sx - tw / 2, sy, f->col, 1);
        }
    }
}

/* --- HUD Overlay inside circular safe zone (r <= 72 around (77, 77)) --- */
static void draw_hud(const band_t *B)
{
    const player_t *p = &G.p[0];
    const class_info_t *ci = loot_class_info(p->cls);

    if (G.boss.active && G.boss.awake && !G.boss.dead) {
        const char *bn = dungeon_boss_name(G.boss.kind);
        int bw_t = text_width(bn, 1) + 6;
        fill_rect(B, LC - bw_t / 2, 13, bw_t, 9, P_INK);
        draw_label(B, bn, 14, P_RED, 1);
        int bw = (G.boss.hp * 66) / (G.boss.max_hp > 0 ? G.boss.max_hp : 1);
        draw_box(B, LC - 34, 23, 68, 7, P_INK, P_GOLD);
        fill_rect(B, LC - 33, 24, bw, 5, P_RED);
    } else {
        char top[28];
        snprintf(top, sizeof(top), "F%d K:%d %dG", G.floor + 1, G.keys, G.run_gold);
        int tw = text_width(top, 1) + 6;
        fill_rect(B, LC - tw / 2, 13, tw, 9, P_INK);
        draw_label(B, top, 14, P_GOLD, 1);
        int bw = (p->hp * 58) / (p->max_hp > 0 ? p->max_hp : 1);
        draw_box(B, LC - 30, 23, 60, 7, P_INK, p->shield_t > 0 ? P_CYAN : P_SILVER);
        fill_rect(B, LC - 29, 24, bw, 5, (p->hp * 4 < p->max_hp) ? P_RED : P_GREEN);
    }

    if (G.mp_active && G.p[1].active) {
        int bw2 = (G.p[1].hp * 36) / (G.p[1].max_hp > 0 ? G.p[1].max_hp : 1);
        draw_box(B, LC - 19, 31, 38, 5, P_INK, P_CYAN);
        fill_rect(B, LC - 18, 32, G.p[1].alive ? bw2 : 0, 3, P_CYAN);
    }

    /* Rim Compass Pointer toward Boss / Open Exit Stairs */
    {
        float tx = G.boss.active ? G.boss.x : 24.5f * TILE_PX;
        float ty = G.boss.active ? G.boss.y : 3.5f * TILE_PX;
        float dx = tx - p->x, dy = ty - p->y;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist > 56.0f) {
            float a = atan2f(dy, dx);
            int ax = LC + (int)(cosf(a) * 62.0f);
            int ay = LC + (int)(sinf(a) * 62.0f);
            draw_circle(B, ax, ay, 3, G.boss.active ? P_RED : P_CYAN);
            put_px(B, ax, ay, P_WHITE);
        }
    }

    /* Lower-left MAP button (Explored Dungeon Minimap) */
    draw_btn(B, 22, 111, 34, 17, P_WALL_DK, P_CYAN, "MAP", P_CYAN);

    /* Lower-right ACT! Action Skill button (also physical BOOT button) */
    bool rdy = p->skill_cd <= 0.01f;
    char sk[10];
    if (rdy) snprintf(sk, sizeof(sk), "ACT!");
    else snprintf(sk, sizeof(sk), "%.0fS", ceilf(p->skill_cd));
    draw_btn(B, 99, 111, 36, 17, rdy ? ci->col_main : P_INK, rdy ? P_GOLD : P_DGREY, sk, P_WHITE);

    if (!G.gyro_ctrl && G.stick_active) {
        draw_ring(B, (int)G.tx0, (int)G.ty0, 14, P_GREY);
        draw_circle(B, (int)(G.tx0 + G.move_x * 11.0f), (int)(G.ty0 + G.move_y * 11.0f), 4, P_CYAN);
    }

    if (G.banner_t > 0) {
        draw_box(B, 23, 38, 109, 21, P_INK, G.banner_col);
        draw_label(B, G.banner_a, 41, G.banner_col, 1);
        draw_label(B, G.banner_b, 50, P_WHITE, 1);
    }
}

/* --- Explored Dungeon Map Overlay (MODE_MAP) --- */
static void draw_map(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    uint8_t fl_dk, fl_lt, wl_dk, wl_mid, wl_lt;
    theme_colors(G.theme, &fl_dk, &fl_lt, &wl_dk, &wl_mid, &wl_lt);

    draw_label(B, "EXPLORED MAP", 13, P_CYAN, 1);
    draw_label(B, dungeon_floor_name(G.floor), 23, P_GOLD, 1);

    /* 28x28 dungeon rendered at 3x3 px per tile (84x84 centered at x=35..119, y=34..118) */
    const int ox = 35, oy = 34, cell = 3;
    draw_box(B, ox - 2, oy - 2, MAP_W * cell + 4, MAP_H * cell + 4, P_BLACK, P_GOLD_DK);

    for (int ty = 0; ty < MAP_H; ty++) {
        int py = oy + ty * cell;
        if (py + cell <= B->y0 || py >= B->y1) continue;
        for (int tx = 0; tx < MAP_W; tx++) {
            if (!G.explored[ty][tx]) continue;
            uint8_t t = G.tiles[ty][tx];
            uint8_t c = P_STONE_LT;
            if (t == T_WALL || t == T_TORCH_WALL) c = wl_mid;
            else if (t == T_CRACKED) c = wl_lt;
            else if (t == T_DOOR) c = P_ORANGE;
            else if (t == T_CHEST || t == T_GOLD_CHEST) c = P_GOLD;
            else if (t == T_KEY) c = P_LAVA_LT;
            else if (t == T_EXIT_OPEN) c = P_CYAN;
            else if (t == T_EXIT_LOCKED) c = P_RED_DK;
            else if (t == T_LAVA) c = P_LAVA;
            else if (t == T_FOOD || t == T_POTION) c = P_GREEN;
            fill_rect(B, ox + tx * cell, py, cell, cell, c);
        }
    }

    /* Explored active monster spawners (purple dots) */
    for (int i = 0; i < MAX_SPAWNERS; i++) {
        if (!G.spawners[i].active) continue;
        int sx = G.spawners[i].tx, sy = G.spawners[i].ty;
        if (sx < MAP_W && sy < MAP_H && G.explored[sy][sx]) {
            fill_rect(B, ox + sx * cell, oy + sy * cell, cell, cell, P_PURPLE);
        }
    }

    /* Boss marker (pulsing red when explored or awake!) */
    if (G.boss.active && !G.boss.dead) {
        int bx = (int)(G.boss.x / TILE_PX), by = (int)(G.boss.y / TILE_PX);
        if (bx >= 0 && bx < MAP_W && by >= 0 && by < MAP_H && (G.explored[by][bx] || G.boss.awake)) {
            fill_rect(B, ox + bx * cell - 1, oy + by * cell - 1, 5, 5, D.blink ? P_RED : P_GOLD);
        }
    }

    /* Co-Op P2 marker (cyan) */
    if (G.mp_active && G.p[1].active) {
        int p2x = (int)(G.p[1].x / TILE_PX), p2y = (int)(G.p[1].y / TILE_PX);
        if (p2x >= 0 && p2x < MAP_W && p2y >= 0 && p2y < MAP_H) {
            fill_rect(B, ox + p2x * cell, oy + p2y * cell, cell, cell, P_CYAN);
        }
    }

    /* Local Hero P0 marker (blinking white/green) */
    int p0x = (int)(G.p[0].x / TILE_PX), p0y = (int)(G.p[0].y / TILE_PX);
    if (p0x >= 0 && p0x < MAP_W && p0y >= 0 && p0y < MAP_H) {
        fill_rect(B, ox + p0x * cell, oy + p0y * cell, cell, cell, D.blink ? P_WHITE : P_GREEN);
    }

    draw_label(B, "TAP TO CLOSE", 126, P_CREAM, 1);
}

/* --- 1. Title Screen (MODE_TITLE) --- */
static void draw_title(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    draw_label(B, "CRYPT", 13, P_GOLD, 2);
    draw_label(B, "RUSH", 29, P_WALL_LT, 2);
    draw_label(B, "1-2P DUNGEON DELVE", 45, P_CREAM, 1);

    /* Showcase all 4 iconic arcade Hero Classes side-by-side! */
    for (int c = 0; c < CLS_COUNT; c++) {
        int hx = 39 + c * 26;
        draw_hero_sprite(B, hx, 62, (uint8_t)c, G.sv.eq_wep[c], G.sv.eq_arm[c],
                         1, 0, G.t * 4.0f + c, false, false, true, false, 1);
    }

    draw_btn(B, 28, 74, 99, 18, P_WALL, P_GOLD, "PLAY DUNGEON", P_WHITE);
    draw_btn(B, 28, 95, 48, 17, G.mp_active ? P_GREEN_DK : P_BLUE_DK, G.mp_active ? P_GREEN : P_CYAN,
             G.mp_active ? "2P ON" : "2P BLE", P_WHITE);
    draw_btn(B, 79, 95, 48, 17, P_BRICK_DK, P_GOLD, "ARMORY", P_GOLD);
    draw_btn(B, 42, 115, 71, 15, P_STONE, P_SILVER, "HOW TO PLAY", P_CREAM);

    char rec[24];
    snprintf(rec, sizeof(rec), "BEST F%d  %luG", G.sv.best_floor > 0 ? G.sv.best_floor : 1, (unsigned long)G.sv.gold);
    draw_label(B, rec, 135, P_GOLD, 1);
}

/* --- 2. Class & Role Selector (MODE_CLASS) with BIG 2x Crisp Pixel Portrait! --- */
static void draw_class_select(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    const class_info_t *ci = loot_class_info((uint8_t)G.ui_cls);
    const weapon_def_t *wp = loot_weapon((uint8_t)G.ui_cls, G.sv.eq_wep[G.ui_cls]);

    draw_label(B, "HERO ROLE", 13, P_GOLD, 1);
    if (G.mp_active) {
        char p2[26];
        snprintf(p2, sizeof(p2), "P2: %s", loot_class_info(G.mp_peer_cls)->name);
        draw_label(B, p2, 22, P_CYAN, 1);
    } else {
        draw_label(B, ci->role, 22, ci->col_main, 1);
    }

    draw_btn(B, 16, 44, 22, 26, P_STONE, P_GOLD, "<", P_WHITE);
    draw_btn(B, 117, 44, 22, 26, P_STONE, P_GOLD, ">", P_WHITE);

    /* Big 2x upscaled Hero Portrait (32x32 crisp pixel art!) */
    draw_box(B, 42, 32, 71, 54, P_STONE_DK, ci->col_main);
    draw_hero_sprite(B, LC, 52, (uint8_t)G.ui_cls, G.sv.eq_wep[G.ui_cls], G.sv.eq_arm[G.ui_cls],
                     1, 0, G.t * 5.0f, false, false, true, false, 2);
    draw_label(B, ci->name, 73, ci->col_accent, 1);

    /* Equipped weapon + Role Skill cleanly below box */
    draw_label(B, wp->name, 88, wp->col, 1);

    draw_btn(B, 28, 98, 99, 17, P_GREEN_DK, P_GREEN, G.mp_active ? "START 2P!" : "ENTER CRYPT", P_WHITE);
    draw_btn(B, 30, 118, 46, 16, P_BRICK_DK, P_GOLD, "GEAR", P_GOLD);
    draw_btn(B, 79, 118, 46, 16, P_STONE, P_SILVER, "BACK", P_WHITE);
}

/* --- 3. Armory / Gear Screen (MODE_GEAR) --- */
static void draw_gear(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    draw_label(B, "CLASS ARMORY", 11, P_GOLD, 1);

    static const char *TABS[4] = {"KNT", "RNG", "MAG", "CLR"};
    for (int c = 0; c < CLS_COUNT; c++) {
        bool sel = (c == G.ui_cls);
        draw_btn(B, 25 + c * 27, 23, 25, 14, sel ? loot_class_info((uint8_t)c)->col_main : P_INK,
                 sel ? P_WHITE : P_DGREY, TABS[c], P_WHITE);
    }

    uint8_t eq_w = G.sv.eq_wep[G.ui_cls];
    uint8_t eq_a = G.sv.eq_arm[G.ui_cls];
    const weapon_def_t *wp = loot_weapon((uint8_t)G.ui_cls, eq_w);
    const armor_def_t  *ar = loot_armor((uint8_t)G.ui_cls, eq_a);

    char wl[28];
    snprintf(wl, sizeof(wl), "W:%s (%d)", wp->name, wp->dmg);
    draw_label(B, wl, 43, wp->col, 1);
    static const char *TLBL[4] = {"T1", "T2", "T3", "T4"};
    for (int t = 0; t < LOOT_TIERS; t++) {
        bool unl = (G.sv.wep_mask[G.ui_cls] & (1u << t)) != 0;
        bool eq  = (t == eq_w);
        draw_btn(B, 22 + t * 28, 56, 26, 16,
                 eq ? P_GOLD_DK : (unl ? P_WALL_DK : P_INK),
                 eq ? P_GOLD : (unl ? P_WALL_LT : P_DGREY), unl ? TLBL[t] : "?", unl ? P_WHITE : P_DGREY);
    }

    char al[28];
    snprintf(al, sizeof(al), "A:%s (+%dHP)", ar->name, ar->hp_bonus);
    draw_label(B, al, 80, ar->col, 1);
    for (int t = 0; t < LOOT_TIERS; t++) {
        bool unl = (G.sv.arm_mask[G.ui_cls] & (1u << t)) != 0;
        bool eq  = (t == eq_a);
        draw_btn(B, 22 + t * 28, 93, 26, 16,
                 eq ? P_TEAL_DK : (unl ? P_WALL_DK : P_INK),
                 eq ? P_CYAN : (unl ? P_GREEN : P_DGREY), unl ? TLBL[t] : "?", unl ? P_WHITE : P_DGREY);
    }

    draw_btn(B, 47, 117, 61, 16, P_STONE, P_SILVER, "BACK", P_WHITE);

    if (G.banner_t > 0 && G.banner_col == P_ORANGE) {
        draw_box(B, 22, 62, 111, 20, P_INK, G.banner_col);
        draw_label(B, G.banner_a, 65, G.banner_col, 1);
        draw_label(B, G.banner_b, 74, P_WHITE, 1);
    }
}

/* --- 4. Pause Menu (MODE_MENU) --- */
static void draw_menu(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    draw_label(B, "CRYPT MENU", 13, P_GOLD, 1);
    draw_btn(B, 30, 26, 95, 15, P_GREEN_DK, P_GREEN, "RESUME", P_WHITE);
    draw_btn(B, 30, 43, 46, 15, P_BRICK_DK, P_GOLD, "GEAR", P_GOLD);
    draw_btn(B, 79, 43, 46, 15, P_WALL, P_WALL_LT, "ROLE", P_WHITE);
    draw_btn(B, 30, 60, 46, 15, P_TEAL_DK, P_CYAN, G.gyro_ctrl ? "GYRO" : "DRAG", P_WHITE);
    static const char *SND[3] = {"SFX:0", "SFX:1", "SFX:2"};
    draw_btn(B, 79, 60, 46, 15, P_STONE, P_SILVER, SND[G.sound_mode % 3], P_CREAM);
    draw_btn(B, 30, 77, 46, 15, P_BLUE_DK, P_CYAN, "2P BLE", P_WHITE);
    draw_btn(B, 79, 77, 46, 15, P_STONE, P_SILVER, "HELP", P_CREAM);
    draw_btn(B, 30, 94, 95, 15, P_WALL_DK, P_WALL_LT, "ZERO TILT", P_CYAN);
    draw_btn(B, 30, 111, 95, 16, P_RED_DK, P_RED, "LIBRARY OS", P_WHITE);
    draw_label(B, "HOLD PWR: OFF", 131, P_GREY, 1);
}

/* --- 5. 2P BLE Co-Op Lobby (MODE_MP) --- */
static void draw_mp(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    draw_label(B, "2P BLE CO-OP", 16, P_CYAN, 1);
    plat_mp_state_t st = plat_mp_state();
    const char *smsg = (st == PLAT_MP_CONNECTED) ? "LINKED! READY!"
                     : (st == PLAT_MP_ADVERTISING) ? "HOSTING..."
                     : (st == PLAT_MP_SCANNING) ? "SCANNING..."
                     : (st == PLAT_MP_CONNECTING) ? "PAIRING..." : "TAP AUTO ON BOTH";
    draw_label(B, smsg, 30, st == PLAT_MP_CONNECTED ? P_GREEN : P_GOLD, 1);

    draw_btn(B, 28, 46, 99, 18, P_WALL, P_CYAN, "AUTO-PAIR 2P", P_WHITE);
    draw_btn(B, 28, 67, 48, 16, P_BLUE_DK, P_BLUE, "HOST", P_WHITE);
    draw_btn(B, 79, 67, 48, 16, P_PURPLE_DK, P_PURPLE, "JOIN", P_WHITE);
    draw_btn(B, 28, 86, 99, 17, G.mp_active ? P_GREEN_DK : P_RED_DK, G.mp_active ? P_GREEN : P_RED,
             G.mp_active ? "START CO-OP!" : "STOP BLE", P_WHITE);
    draw_btn(B, 47, 114, 61, 16, P_STONE, P_SILVER, "BACK", P_WHITE);
}

/* --- 6. Help Pages (MODE_HELP) --- */
static void draw_help(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_VOID);
    char hdr[20];
    snprintf(hdr, sizeof(hdr), "GUIDE %d/3", G.help_page + 1);
    draw_label(B, hdr, 15, P_GOLD, 1);
    if (G.help_page == 0) {
        draw_label(B, "TILT WATCH: MOVE", 34, P_WHITE, 1);
        draw_label(B, "TAP SCREEN: ATK!", 46, P_CYAN, 1);
        draw_label(B, "MAP: EXPLORED", 58, P_GREEN, 1);
        draw_label(B, "ACT!/BOOT: SKILL", 70, P_GOLD, 1);
        draw_label(B, "PWR: MENU/GEAR", 82, P_ORANGE, 1);
        draw_label(B, "HOLD PWR: OFF", 96, P_RED, 1);
    } else if (G.help_page == 1) {
        draw_label(B, "4 HERO ROLES:", 32, P_CYAN, 1);
        draw_label(B, "KNT: SHIELD SLAM", 46, P_RED, 1);
        draw_label(B, "RNG: VOLLEY DASH", 58, P_GREEN, 1);
        draw_label(B, "MAG: NOVA BLAST", 70, P_BLUE, 1);
        draw_label(B, "CLR: PARTY HEAL", 82, P_GOLD, 1);
        draw_label(B, "REVIVE ALLY 1.5S", 96, P_WHITE, 1);
    } else {
        draw_label(B, "CHEST LOOT:", 32, P_GOLD, 1);
        draw_label(B, "16 WEAPONS +", 46, P_CYAN, 1);
        draw_label(B, "16 CLASS ARMORS!", 58, P_GREEN, 1);
        draw_label(B, "KEYS OPEN VAULTS", 72, P_GOLD, 1);
        draw_label(B, "SLAY BOSS ->", 84, P_RED, 1);
        draw_label(B, "GOLD CHEST+EXIT!", 96, P_WHITE, 1);
    }
    draw_btn(B, 28, 116, 46, 16, P_WALL, P_CYAN, "NEXT", P_WHITE);
    draw_btn(B, 80, 116, 46, 16, P_STONE, P_SILVER, "BACK", P_WHITE);
}

/* --- 7. Main World Play & Overlays --- */
static void draw_world(const band_t *B)
{
    uint8_t fl_dk, fl_lt, wl_dk, wl_mid, wl_lt;
    theme_colors(G.theme, &fl_dk, &fl_lt, &wl_dk, &wl_mid, &wl_lt);
    fill_rect(B, 0, 0, LW, LH, P_VOID);

    int tx0 = (D.cam_x / TILE_PX) - 1;
    int tx1 = ((D.cam_x + LW) / TILE_PX) + 1;
    int ty0 = ((D.cam_y + B->y0) / TILE_PX) - 1;
    int ty1 = ((D.cam_y + B->y1) / TILE_PX) + 1;
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 >= MAP_W) tx1 = MAP_W - 1;
    if (ty1 >= MAP_H) ty1 = MAP_H - 1;

    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * TILE_PX - D.cam_y;
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TILE_PX - D.cam_x;
            draw_dungeon_tile(B, tx, ty, sx, sy, fl_dk, fl_lt, wl_dk, wl_mid, wl_lt);
        }
    }

    for (int i = 0; i < MAX_SPAWNERS; i++) if (G.spawners[i].active) draw_spawner(B, &G.spawners[i]);
    for (int i = 0; i < MAX_ENEMIES; i++) if (G.enemies[i].active) draw_enemy(B, &G.enemies[i]);
    draw_boss(B);

    if (G.p[1].active) {
        draw_hero_sprite(B, (int)G.p[1].x - D.cam_x, (int)G.p[1].y - D.cam_y,
                         G.p[1].cls, G.p[1].wep, G.p[1].arm, G.p[1].fx, G.p[1].fy,
                         G.p[1].anim, G.p[1].hit_t > 0, G.p[1].shield_t > 0, G.p[1].alive, true, 1);
    }
    if (G.p[0].active) {
        draw_hero_sprite(B, (int)G.p[0].x - D.cam_x, (int)G.p[0].y - D.cam_y,
                         G.p[0].cls, G.p[0].wep, G.p[0].arm, G.p[0].fx, G.p[0].fy,
                         G.p[0].anim, G.p[0].hit_t > 0, G.p[0].shield_t > 0, G.p[0].alive, false, 1);
    }

    draw_projectiles_and_fx(B);
    draw_hud(B);
}

void draw_band(const band_t *B)
{
    switch (G.mode) {
    case MODE_TITLE:       draw_title(B); break;
    case MODE_CLASS:       draw_class_select(B); break;
    case MODE_GEAR:        draw_gear(B); break;
    case MODE_MENU:        draw_menu(B); break;
    case MODE_MP:          draw_mp(B); break;
    case MODE_HELP:        draw_help(B); break;
    case MODE_PLAY:        draw_world(B); break;
    case MODE_MAP:         draw_map(B); break;
    case MODE_FLOOR_INTRO:
        fill_rect(B, 0, 0, LW, LH, P_VOID);
        draw_label(B, "ENTERING FLOOR", 46, P_GREY, 1);
        draw_label(B, dungeon_floor_name(G.floor), 60, P_GOLD, 1);
        draw_label(B, "BOSS:", 78, P_RED, 1);
        draw_label(B, dungeon_boss_name((uint8_t)(G.floor % 4)), 90, P_WHITE, 1);
        draw_label(B, "SMASH & LOOT!", 112, P_CYAN, 1);
        break;
    case MODE_FLOOR_CLEAR:
        fill_rect(B, 0, 0, LW, LH, P_VOID);
        draw_label(B, "FLOOR CLEARED!", 36, P_GOLD, 1);
        draw_label(B, dungeon_floor_name(G.floor), 52, P_CYAN, 1);
        {
            char st[28];
            snprintf(st, sizeof(st), "KILLS:%d GOLD:%d", G.run_kills, G.run_gold);
            draw_label(B, st, 72, P_WHITE, 1);
            snprintf(st, sizeof(st), "CHESTS OPENED: %d", G.run_chests);
            draw_label(B, st, 86, P_GREEN, 1);
        }
        draw_btn(B, 28, 106, 99, 18, P_GREEN_DK, P_GREEN, "NEXT FLOOR >", P_WHITE);
        break;
    case MODE_GAMEOVER:
    case MODE_VICTORY:
        fill_rect(B, 0, 0, LW, LH, P_VOID);
        draw_label(B, G.mode == MODE_VICTORY ? "CITADEL CONQUERED!" : "HERO FALLEN", 32,
                   G.mode == MODE_VICTORY ? P_GOLD : P_RED, 1);
        {
            char st[28];
            snprintf(st, sizeof(st), "FLOOR %d  KILLS %d", G.floor + 1, G.run_kills);
            draw_label(B, st, 52, P_WHITE, 1);
            snprintf(st, sizeof(st), "GOLD:%d  CHESTS:%d", G.run_gold, G.run_chests);
            draw_label(B, st, 66, P_GOLD, 1);
            draw_label(B, "GEAR SAVED!", 78, P_CYAN, 1);
        }
        draw_btn(B, 28, 92, 99, 18, P_GREEN_DK, P_GREEN,
                 G.mode == MODE_VICTORY ? "ENDLESS DELVE" : "RETRY FLOOR", P_WHITE);
        draw_btn(B, 28, 113, 48, 16, P_WALL, P_CYAN, "ROLE", P_WHITE);
        draw_btn(B, 79, 113, 48, 16, P_STONE, P_SILVER, "TITLE", P_WHITE);
        break;
    case MODE_DARK:
        fill_rect(B, 0, 0, LW, LH, P_BLACK);
        break;
    }
}

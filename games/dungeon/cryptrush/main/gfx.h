// Crypt Rush 8-bit indexed palette (vivid classic arcade dungeon colors on 155x155 AMOLED).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "pixfont.h"

#define LW      155
#define LH      155
#define LWP     160
#define LC      77
#define VIEW_R  74
#define TILE    8

typedef struct {
    uint8_t *px;
    int      y0, y1;
} band_t;

/* Classic Arcade Dungeon Palette — deep high-contrast floors + vivid jewel-toned walls & heroes */
enum {
    P_BLACK = 0,
    P_INK,          /* crisp dark outline #08090F */
    P_VOID,         /* deep dungeon black-blue #0D101B */

    /* Floor 1: Classic Arcade Cobalt-Stone Dungeon */
    P_STONE_DK,     /* dark stone floor #141826 */
    P_STONE,        /* mid stone floor #1E2438 */
    P_STONE_LT,     /* floor crack highlight #2C3552 */
    P_WALL_DK,      /* cobalt mortar shadow #192A5E */
    P_WALL,         /* classic arcade royal-blue brick #2E54B8 */
    P_WALL_LT,      /* bright steel-blue wall bevel #6694FF */

    /* Floor 2: Golden Sandstone & Emerald Catacomb */
    P_MOSS_DK,      /* deep catacomb floor #101E17 */
    P_MOSS,         /* mid catacomb floor #1A3024 */
    P_MOSS_LT,      /* vivid slime/acid emerald #4EE85E */
    P_SAND_DK,      /* sandstone shadow #5A3610 */
    P_SAND,         /* warm ochre brick #B8741E */
    P_SAND_LT,      /* bright golden bevel #F5B841 */

    /* Floor 3: Vivid Crimson Brick & Molten Lava Foundry */
    P_LAVA_DK,      /* obsidian foundry floor #1D0D10 */
    P_LAVA,         /* molten magma orange-red #F45B1A */
    P_LAVA_LT,      /* blazing yellow-orange #FFCF38 */
    P_BRICK_DK,     /* deep brick shadow #5E1218 */
    P_BRICK,        /* classic arcade red brick #C62832 */
    P_BRICK_LT,     /* bright coral brick bevel #FF6B6B */

    /* Floor 4: Royal Turquoise-Cyan & Amethyst Citadel */
    P_OBSID_DK,     /* deep citadel floor #120E24 */
    P_OBSID,        /* mid citadel floor #20193C */
    P_OBSID_LT,     /* vivid arcane cyan-teal wall bevel #42E8F5 */
    P_CITE_DK,      /* deep teal-indigo mortar #0F465E */
    P_CITE,         /* classic arcade turquoise brick #188FA8 */

    /* Iconic High-Contrast Hero, Monster, Treasure & UI Colors */
    P_WHITE,        /* pure white highlight #FFFFFF */
    P_CREAM,        /* bone / ivory plate #F6EDD4 */
    P_SILVER,       /* bright polished steel #CFD8E6 */
    P_GREY,         /* mid iron steel #8C98AD */
    P_DGREY,        /* dark iron #444C5E */
    P_GOLD,         /* blazing arcade treasure gold #FFD426 */
    P_GOLD_DK,      /* antique bronze-gold #B87B14 */
    P_RED,          /* classic warrior crimson #F22E38 */
    P_RED_DK,       /* deep ruby cloak shadow #94141E */
    P_BLUE,         /* classic wizard electric blue #2B7FFF */
    P_BLUE_DK,      /* deep wizard royal navy #16449E */
    P_CYAN,         /* diamond / ice arcane #3CEBFF */
    P_TEAL,         /* turquoise accent #1EC8A6 */
    P_TEAL_DK,      /* dark teal #0E6E5E */
    P_GREEN,        /* classic ranger vivid emerald #2AD44B */
    P_GREEN_DK,     /* forest cloak shadow #147A2A */
    P_PURPLE,       /* arcane violet #B44CFF */
    P_PURPLE_DK,    /* deep necromancer purple #5A1B8E */
    P_ORANGE,       /* torch flame / bronze #FF8C1A */
    P_BROWN,        /* warm oak chest / leather #A85E24 */
    P_BROWN_DK,     /* dark wood shadow #5C3010 */
    P_SKIN,         /* warm hero skin #F8C496 */
    P_SKIN_DK,      /* skin shade #C88B60 */
    P_PINK,         /* magic spark / roast #FF66B2 */
    P_COUNT
};

extern const uint16_t gfx_palette[P_COUNT];

void gfx_init_palette(void);
void put_px(const band_t *B, int x, int y, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border);
void draw_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_ring(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_line(const band_t *B, int x0, int y0, int x1, int y1, uint8_t c);
int  text_width(const char *s, int scale);
void draw_text(const band_t *B, const char *s, int x, int y, uint8_t c, int scale);
void draw_label(const band_t *B, const char *s, int y, uint8_t c, int scale);
void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t border, const char *txt, uint8_t tc);

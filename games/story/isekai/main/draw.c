// Hero Story: 60 FPS 16-bit Pixel-Art Anime Comedy Renderer (155x155 circular AMOLED).
// 256-color pixel-art anime backgrounds, 28 chroma-extracted anime character & boss sprites,
// living 60 FPS sakura/ember/wind particles, flashing QTE cues & manga speech bubbles!
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t s_bg_cache[LH][LW];
static int     s_bg_loaded = -1;

static struct {
    bool  blink, fast;
    int   sx, sy;    /* camera shake offset */
    float u;         /* 0..1 normalized progress inside current phase */
    art_bg_id_t want_bg;
} D;

static art_bg_id_t bg_for_mode(void)
{
    if (G.mode == MODE_TITLE)  return ART_BG_TITLE;
    if (G.mode == MODE_ENDING) return ART_BG_ENDING;
    if (G.mode == MODE_PLAY || G.mode == MODE_EP_SELECT || G.mode == MODE_GAG_GALLERY) {
        int ep = (G.mode == MODE_PLAY) ? G.ep : G.sel_ep;
        if (ep < 0 || ep >= NUM_EPISODES) ep = 0;
        return (art_bg_id_t)EPISODES[ep].bg;
    }
    return ART_BG_MEADOW;
}

void draw_prepare(void)
{
    D.blink = ((int)(G.t * 3.5f) & 1) != 0;
    D.fast  = ((int)(G.t * 10.0f) & 1) != 0;
    D.sx = G.shake > 0 ? (int)lroundf(sinf(G.t * 95.0f) * 3.0f) : 0;
    D.sy = G.shake > 0 ? (int)lroundf(cosf(G.t * 110.0f) * 2.5f) : 0;
    D.u = G.ph_dur > 0.01f ? (G.ph_t / G.ph_dur) : 0.0f;
    if (D.u > 1.0f) D.u = 1.0f;

    D.want_bg = bg_for_mode();
    if ((int)D.want_bg != s_bg_loaded) {
        art_decode_bg(D.want_bg, s_bg_cache);
        s_bg_loaded = (int)D.want_bg;
    }
}

/* ------------------------------------------------------------------ Fast Cached BG & Living Anime FX */

static void blit_cached_bg(const band_t *B, bool dim)
{
    for (int y = B->y0; y < B->y1; y++) {
        uint8_t *dst = B->px + (y - B->y0) * LWP;
        if (!dim) {
            memcpy(dst, s_bg_cache[y], LW);
        } else {
            /* Subtle anime checkerboard darken for dramatic eye-catch / menu backdrop */
            const uint8_t *src = s_bg_cache[y];
            for (int x = 0; x < LW; x++) {
                dst[x] = ((x + y) & 1) ? P_NIGHT_HI : src[x];
            }
        }
    }
}

static void draw_sparkle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (cy + r < B->y0 || cy - r >= B->y1) return;
    draw_line(B, cx - r, cy, cx + r, cy, c);
    draw_line(B, cx, cy - r, cx, cy + r, c);
    put_px(B, cx, cy, P_WHITE);
}

static void draw_heart(const band_t *B, int x, int y, bool full)
{
    if (y + 6 < B->y0 || y >= B->y1) return;
    uint8_t c  = full ? P_RED : P_DGREY;
    uint8_t hi = full ? P_SAKURA : P_GREY;
    /* Crisp 7x6 pixel heart with dark ink outline */
    fill_rect(B, x + 1, y,     2, 1, P_INK);
    fill_rect(B, x + 4, y,     2, 1, P_INK);
    fill_rect(B, x,     y + 1, 7, 2, P_INK);
    fill_rect(B, x + 1, y + 3, 5, 1, P_INK);
    fill_rect(B, x + 2, y + 4, 3, 1, P_INK);
    put_px(B,    x + 3, y + 5, P_INK);

    fill_rect(B, x + 1, y + 1, 2, 2, c);
    fill_rect(B, x + 4, y + 1, 2, 2, c);
    fill_rect(B, x + 3, y + 2, 1, 2, c);
    fill_rect(B, x + 2, y + 3, 3, 1, c);
    put_px(B,    x + 3, y + 4, c);
    put_px(B,    x + 1, y + 1, hi);
}

static void draw_ground_shadow(const band_t *B, int cx, int y, int rx)
{
    if (y + 2 < B->y0 || y - 1 >= B->y1) return;
    fill_rect(B, cx - rx + 2, y - 1, (rx - 2) * 2, 1, P_SHADE);
    fill_rect(B, cx - rx,     y,     rx * 2,       2, P_INK);
    fill_rect(B, cx - rx + 3, y + 2, (rx - 3) * 2, 1, P_SHADE);
}

/* Living 60 FPS anime atmosphere particles over painted pixel-art backgrounds */
static void draw_bg_atmosphere(const band_t *B, art_bg_id_t bg)
{
    if (bg == ART_BG_TITLE || bg == ART_BG_MEADOW) {
        /* Gently drifting pink sakura petals! */
        for (int i = 0; i < 7; i++) {
            float p = G.t * (14.0f + (float)(i % 3) * 5.0f) + (float)i * 29.0f;
            int px = (int)fmodf(p * 1.1f + sinf(G.t * 2.5f + (float)i) * 8.0f + 160.0f, 155.0f);
            int py = (int)fmodf(p * 0.75f + (float)i * 23.0f, 155.0f);
            if (py + 2 >= B->y0 && py - 1 < B->y1) {
                put_px(B, px,     py,     P_SAKURA_LT);
                put_px(B, px + 1, py,     P_SAKURA);
                put_px(B, px + 1, py + 1, P_SAKURA);
            }
        }
    } else if (bg == ART_BG_CLOUDS || bg == ART_BG_ENDING || bg == ART_BG_SUNSET) {
        /* Shimmering golden celestial stardust sparkles */
        for (int i = 0; i < 6; i++) {
            int px = 22 + ((i * 29) % 112);
            int py = 20 + ((i * 23 + (int)(G.t * 8.0f)) % 88);
            int r = (((int)(G.t * 4.0f) + i) % 3 == 0) ? 3 : 1;
            draw_sparkle(B, px, py, r, (i & 1) ? P_GOLD_HI : P_WHITE);
        }
    } else if (bg == ART_BG_SKY) {
        /* Upward rushing skydiving anime wind streaks! */
        for (int i = 0; i < 8; i++) {
            int px = 14 + ((i * 19) % 128);
            int py = 155 - ((int)(G.t * 140.0f + (float)i * 27.0f) % 165);
            if (py + 12 >= B->y0 && py < B->y1) {
                draw_line(B, px, py, px, py + 10, (i & 1) ? P_WHITE : P_SKY_LO);
            }
        }
    } else if (bg == ART_BG_LAVA) {
        /* Rising glowing volcanic lava embers */
        for (int i = 0; i < 8; i++) {
            int px = 18 + ((i * 21) % 120) + (int)(sinf(G.t * 4.0f + (float)i) * 4.0f);
            int py = 148 - ((int)(G.t * 36.0f + (float)i * 19.0f) % 120);
            if (py + 2 >= B->y0 && py - 1 < B->y1) {
                put_px(B, px, py, (i & 1) ? P_GOLD_HI : P_ORANGE);
                put_px(B, px, py + 1, P_RED_HI);
            }
        }
    } else if (bg == ART_BG_CASTLE && G.ep == 8) {
        /* Spinning Neon Disco Ball in Ep.9! */
        draw_line(B, LC, 0, LC, 24, P_SILVER);
        draw_circle(B, LC, 28, 9, P_INK);
        draw_circle(B, LC, 28, 8, D.fast ? P_CYAN_HI : P_PINK);
        draw_circle(B, LC - 2, 26, 3, P_WHITE);
        draw_sparkle(B, LC - 9, 26, 3, P_GOLD_HI);
        draw_sparkle(B, LC + 9, 30, 3, P_CYAN_HI);
    } else if (bg == ART_BG_THRONE) {
        /* Floating violet arcane sparks */
        for (int i = 0; i < 6; i++) {
            int px = 20 + ((i * 25) % 116);
            int py = 140 - ((int)(G.t * 28.0f + (float)i * 23.0f) % 110);
            if (py + 2 >= B->y0 && py - 1 < B->y1) {
                put_px(B, px, py, (i & 1) ? P_PURPLE_HI : P_PINK);
            }
        }
    }
}

/* ------------------------------------------------------------------ Episode-Specific Pixel-Art Scenes */

static void draw_episode_scene(const band_t *B)
{
    const episode_t *e = &EPISODES[G.ep];
    blit_cached_bg(B, false);
    draw_bg_atmosphere(B, (art_bg_id_t)e->bg);

    if (G.phase == PH_QTE || G.phase == PH_SUCCESS) {
        draw_speedlines(B, G.t * 4.5f, G.phase == PH_SUCCESS ? P_GOLD_HI : P_WHITE, 14);
    }

    int bob   = (int)lroundf(sinf(G.t * 8.0f) * 2.0f);
    int floaty = (int)lroundf(sinf(G.t * 4.8f) * 3.0f);
    int sx = D.sx, sy = D.sy;
    float u = D.u;
    const int GY = 112; /* Clean ground line above manga speech bubble */

    switch (G.ep) {
    case 0: { /* EP.1: TURBO RAMEN KEI-TRUCK ON CROSSWALK */
        int tx = (G.phase == PH_SETUP)   ? (138 - (int)(u * 34)) :
                 (G.phase == PH_QTE)     ? (104 - (int)(u * 20)) :
                 (G.phase == PH_SUCCESS) ? (84  - (int)(u * 54)) : 102;
        int tbob = (G.phase == PH_FAIL) ? 0 : (((int)(G.t * 18.0f) & 1) ? -1 : 0);

        if (G.phase == PH_SUCCESS) {
            /* Swirling cyan-violet isekai summoning portal on right! */
            draw_circle(B, 114 + sx, 74 + sy, 21, P_PURPLE);
            draw_circle(B, 114 + sx, 74 + sy, 16, P_CYAN);
            draw_circle(B, 114 + sx, 74 + sy, 10, P_CYAN_HI);
            draw_circle(B, 114 + sx, 74 + sy, 5,  P_WHITE);
            draw_sparkle(B, 100 + sx, 58 + sy, 4, P_GOLD_HI);
            draw_sparkle(B, 126 + sx, 88 + sy, 3, P_WHITE);

            art_draw_sprite(B, SPR_TRUCK, tx + sx, GY + tbob + sy, false);
            /* Kenji backflips cleanly over the truck roof straight into the portal! */
            int kx = 56 + (int)(u * 46);
            int ky = 92 - (int)(sinf(u * 3.14159f) * 24.0f);
            art_draw_sprite(B, SPR_KENJI_LEAP, kx + sx, ky + sy, true);
        } else if (G.phase == PH_FAIL) {
            art_draw_sprite(B, SPR_TRUCK, tx + sx, GY + sy, false);
            draw_ground_shadow(B, 46 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_CONE, 46 + sx, GY + sy, false);
            draw_sparkle(B, 34 + sx, 54 + sy, 3, P_GOLD_HI);
            draw_sparkle(B, 60 + sx, 60 + sy, 3, P_WHITE);
        } else {
            draw_ground_shadow(B, 42 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_TRUCK, tx + sx, GY + tbob + sy, false);
            art_draw_sprite(B, SPR_KENJI_PANIC, 42 + sx, GY + bob + sy, false);
        }
        break;
    }

    case 1: { /* EP.2: USELESS GODDESS LUMI + GOLDEN FRYING PAN */
        int lx = 110 + sx, ly = GY - 2 + floaty + sy;
        art_draw_sprite(B, G.phase == PH_SUCCESS ? SPR_LUMI_PANIC : SPR_LUMI_SMUG, lx, ly, false);

        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 52 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 52 + sx, GY + sy, false);
            draw_sparkle(B, 70 + sx, 64 + sy, 5, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            int drop_y = 88 + (int)(u * 30.0f);
            art_draw_sprite(B, SPR_KENJI_BOXERS, 52 + sx, drop_y + sy, false);
        } else {
            /* Gleaming Golden Frying Pan floating tantalizingly between them! */
            int py = 82 + (int)lroundf(sinf(G.t * 7.0f) * 4.0f);
            art_draw_sprite_center(B, SPR_SKILLET, 78 + sx, py + sy, false);
            draw_sparkle(B, 86 + sx, py - 10 + sy, 4, D.fast ? P_GOLD_HI : P_WHITE);
            draw_ground_shadow(B, 42 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_HERO, 42 + sx, GY + bob + sy, false);
        }
        break;
    }

    case 2: { /* EP.3: SKYDIVING INTO GIANT FLUFFY SKY-COW vs HAYSTACK */
        /* Soft Golden Haystack on bottom-left */
        art_draw_sprite(B, SPR_HAYSTACK, 38 + sx, GY + 4 + sy, false);
        /* Goofy Flying Winged Sky-Cow floating on right! */
        int cow_y = 94 + (int)lroundf(sinf(G.t * 6.0f) * 5.0f);
        art_draw_sprite(B, SPR_SKYCOW, 110 + sx, cow_y + sy, false);

        if (G.phase == PH_SUCCESS) {
            art_draw_sprite(B, SPR_KENJI_SMUG, 40 + sx, GY - 10 + sy, false);
            draw_sparkle(B, 56 + sx, 56 + sy, 5, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            /* Bouncing wildly off the Sky-Cow like a trampoline! */
            int by = 92 - (int)(fabsf(sinf(u * 9.5f)) * 32.0f);
            art_draw_sprite(B, SPR_KENJI_DIZZY, 82 + sx, by + sy, false);
        } else {
            int ky = 88 + (int)(u * 14.0f);
            art_draw_sprite(B, SPR_KENJI_LEAP, 64 + sx, ky + sy, false);
        }
        break;
    }

    case 3: { /* EP.4: GUILD LV.99 BARBARIAN BICEP FLEX */
        int bx = 108 + sx, by = GY + sy;
        draw_ground_shadow(B, bx, by, 18);
        art_draw_sprite(B, SPR_BARBARIAN, bx, by + ((G.phase == PH_QTE && D.fast) ? -2 : 0), false);
        if (G.phase == PH_QTE) {
            /* Sparkling flexing anime muscle shockwave rings! */
            draw_ring(B, bx - 12, by - 40, 10 + (D.fast ? 5 : 0), P_GOLD_HI);
            draw_sparkle(B, bx - 20, by - 46, 4, P_WHITE);
            draw_sparkle(B, bx + 20, by - 46, 4, P_GOLD_HI);
        }

        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 46 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_DUCK, 46 + sx, GY + sy, false);
            draw_sparkle(B, bx, by - 54, 6, P_CYAN_HI);
        } else if (G.phase == PH_FAIL) {
            /* Blasting off into a classic anime twinkle star through the ceiling! */
            draw_circle(B, 54 + sx, 38 + sy, 9, P_INK);
            draw_sparkle(B, 54 + sx, 38 + sy, D.fast ? 8 : 5, P_GOLD_HI);
            draw_sparkle(B, 54 + sx, 38 + sy, 3, P_WHITE);
        } else {
            draw_ground_shadow(B, 44 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_PANIC, 44 + sx, GY + bob + sy, false);
        }
        break;
    }

    case 4: { /* EP.5: 500 FLYING ANGRY CABBAGES! */
        for (int i = 0; i < 4; i++) {
            int cx = 138 - (int)(u * 52.0f) - i * 11;
            int cy = 62 + ((i * 19) % 34) + (int)lroundf(sinf(G.t * 10.0f + (float)i) * 3.0f);
            if (G.phase == PH_SUCCESS) cx = 90 + (int)(u * 56.0f) + i * 9;
            art_draw_sprite_center(B, SPR_CABBAGE, cx + sx, cy + sy, G.phase == PH_SUCCESS);
        }
        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 50 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 50 + sx, GY + sy, false);
            draw_sparkle(B, 72 + sx, 68 + sy, 6, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            /* Buried under a mountain of angry cabbages with Kenji dizzy inside! */
            draw_ground_shadow(B, 77 + sx, GY + sy, 28);
            art_draw_sprite(B, SPR_KENJI_DIZZY, 77 + sx, GY - 2 + sy, false);
            art_draw_sprite_center(B, SPR_CABBAGE, 52 + sx, GY - 10 + sy, false);
            art_draw_sprite_center(B, SPR_CABBAGE, 102 + sx, GY - 10 + sy, true);
            art_draw_sprite_center(B, SPR_CABBAGE, 77 + sx, GY - 4 + sy, false);
        } else {
            draw_ground_shadow(B, 44 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_HERO, 44 + sx, GY + bob + sy, true);
        }
        break;
    }

    case 5: { /* EP.6: CROWNED BERRY KING SLIME */
        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 106 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 106 + sx, GY + sy, true);
            /* Cute bouncing mini purple slimes on left */
            for (int i = 0; i < 3; i++) {
                int mx = 34 + i * 19;
                int my = GY - 6 - (int)(fabsf(sinf(G.t * 8.0f + (float)i * 1.4f)) * 12.0f);
                draw_circle(B, mx + sx, my + sy, 8, P_INK);
                draw_circle(B, mx + sx, my + sy, 7, P_PURPLE);
                draw_circle(B, mx - 2 + sx, my - 2 + sy, 3, P_PURPLE_HI);
                put_px(B, mx - 2 + sx, my + sy, P_WHITE);
                put_px(B, mx + 2 + sx, my + sy, P_WHITE);
            }
        } else if (G.phase == PH_FAIL) {
            /* Trapped right behind glossy purple Berry King Slime! */
            draw_ground_shadow(B, 77 + sx, GY + sy, 26);
            art_draw_sprite(B, SPR_SLIME_KING, 77 + sx, GY + 2 + sy, false);
            art_draw_sprite(B, SPR_KENJI_PANIC, 77 + sx, GY - 4 + sy, false);
            draw_ring(B, 77 + sx, GY - 26 + sy, 28, P_PURPLE_HI);
        } else {
            int jump = (int)(fabsf(sinf(G.t * 6.0f)) * 14.0f);
            draw_ground_shadow(B, 104 + sx, GY + sy, 24);
            art_draw_sprite(B, SPR_SLIME_KING, 104 + sx, GY - jump + sy, false);
            draw_ground_shadow(B, 42 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_PANIC, 42 + sx, GY + bob + sy, false);
        }
        break;
    }

    case 6: { /* EP.7: BRIDGE OF DOOM FLAMING BOULDER */
        const int BRIDGE_Y = 104;
        int bx = 132 - (int)(u * 64.0f);
        if (G.phase == PH_FAIL) {
            /* Chilling smugly in steaming wooden Japanese hot-spring tub right in the lava! */
            art_draw_sprite(B, SPR_KENJI_HOTTUB, 77 + sx, GY + 4 + sy, false);
        } else {
            int bspin = (int)lroundf(sinf(G.t * 16.0f) * 2.0f);
            art_draw_sprite_center(B, SPR_BOULDER, bx + sx, BRIDGE_Y - 22 + bspin + sy, false);
            if (G.phase == PH_SUCCESS) {
                art_draw_sprite(B, SPR_KENJI_LEAP, 68 + sx, 74 + sy, true);
                draw_sparkle(B, 84 + sx, 46 + sy, 5, P_GOLD_HI);
            } else {
                draw_ground_shadow(B, 44 + sx, BRIDGE_Y + sy, 14);
                art_draw_sprite(B, SPR_KENJI_PANIC, 44 + sx, BRIDGE_Y + bob + sy, false);
            }
        }
        break;
    }

    case 7: { /* EP.8: COMBAT MAID NINJA TEACUPS */
        draw_ground_shadow(B, 110 + sx, GY + sy, 16);
        art_draw_sprite(B, SPR_MAID, 110 + sx, GY + sy, false);

        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 46 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 46 + sx, GY + sy, false);
            draw_sparkle(B, 68 + sx, 68 + sy, 5, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            draw_ground_shadow(B, 48 + sx, GY + sy, 14);
            art_draw_sprite(B, SPR_KENJI_APRON, 48 + sx, GY + sy, false);
        } else {
            /* Glowing porcelain teacup projectile streaking across! */
            int cx = 86 - (int)(u * 32.0f);
            draw_circle(B, cx + sx, 78 + sy, 5, P_CYAN_HI);
            draw_circle(B, cx + sx, 78 + sy, 3, P_WHITE);
            draw_line(B, cx + 5 + sx, 78 + sy, cx + 18 + sx, 78 + sy, P_GOLD_HI);
            draw_ground_shadow(B, 44 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_HERO, 44 + sx, GY + bob + sy, true);
        }
        break;
    }

    case 8: { /* EP.9: DISCO LASER HALLWAY */
        int ly = 75;
        if (G.phase == PH_SUCCESS) {
            /* Bright neon disco beam firing cleanly OVER crouching Kenji! */
            fill_rect(B, 6, ly - 10, LW - 12, 6, D.fast ? P_CYAN : P_PINK);
            fill_rect(B, 6, ly - 8,  LW - 12, 2, P_WHITE);
            draw_ground_shadow(B, 77 + sx, GY + sy, 16);
            art_draw_sprite(B, SPR_KENJI_DUCK, 77 + sx, GY + sy, false);
            draw_sparkle(B, 77 + sx, 56 + sy, 5, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            draw_ground_shadow(B, 77 + sx, GY + sy, 16);
            art_draw_sprite(B, SPR_KENJI_AFRO, 77 + sx, GY + sy, false);
            draw_sparkle(B, 56 + sx, 64 + sy, 4, P_CYAN_HI);
            draw_sparkle(B, 98 + sx, 62 + sy, 4, P_GOLD_HI);
        } else {
            draw_ground_shadow(B, 77 + sx, GY + sy, 16);
            art_draw_sprite(B, SPR_KENJI_PANIC, 77 + sx, GY + bob + sy, false);
            fill_rect(B, 6, ly, LW - 12, 5, D.fast ? P_CYAN_HI : P_PINK);
            fill_rect(B, 6, ly + 1, LW - 12, 3, P_WHITE);
        }
        break;
    }

    case 9: { /* EP.10: EDGELORD GENERAL + 20-FOOT CLAYMORE */
        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 42 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 42 + sx, GY + sy, false);
            /* Edgelord chasing the golden 50% OFF coupon! */
            art_draw_sprite(B, SPR_EDGELORD, 108 + sx, GY + 8 + sy, true);
            draw_pill(B, 106 + sx, 50 + sy, 26, 13, P_GOLD_HI, P_RED, P_WHITE);
            draw_text(B, "50%", 110 + sx, 53 + sy, P_RED, 1);
        } else if (G.phase == PH_FAIL) {
            art_draw_sprite(B, SPR_EDGELORD, 106 + sx, GY + sy, false);
            draw_ground_shadow(B, 46 + sx, GY + sy, 14);
            art_draw_sprite(B, SPR_KENJI_SLEEP, 46 + sx, GY + sy, false);
            draw_text_outline(B, "ZZZ", 60 + sx, 56 + sy, P_CYAN_HI, P_INK, 1);
        } else {
            draw_ground_shadow(B, 104 + sx, GY + sy, 22);
            art_draw_sprite(B, SPR_EDGELORD, 104 + sx, GY + sy, false);
            draw_ground_shadow(B, 40 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_PANIC, 40 + sx, GY + bob + sy, false);
        }
        break;
    }

    case 10: { /* EP.11: CRIMSON MECHA-DRAGON SNEEZE BEAM -> SHY CHIBI DRAGON! */
        if (G.phase == PH_SUCCESS) {
            draw_ground_shadow(B, 48 + sx, GY + sy, 15);
            art_draw_sprite(B, SPR_KENJI_SMUG, 48 + sx, GY + sy, false);
            /* Adorable blushing shy Chibi Red Dragon! */
            draw_ground_shadow(B, 108 + sx, GY + sy, 14);
            art_draw_sprite(B, SPR_CHIBI_DRAGON, 108 + sx, GY + bob + sy, false);
            draw_sparkle(B, 86 + sx, 64 + sy, 5, P_PINK);
        } else {
            /* Colossal Crimson Mecha-Dragon Boss on right! */
            art_draw_sprite(B, SPR_MECHADRAGON, 114 + sx, GY - 2 + sy, false);
            /* Roaring cel-shaded anime dragon fire-breath cone on Beat 1 or Fail! */
            if (G.beat == 1 || G.phase == PH_FAIL) {
                int fl = D.fast ? 2 : -1;
                draw_tri(B, 90 + sx, 79 + sy, 14 + sx, 65 + fl + sy, 14 + sx, 93 - fl + sy, P_RED);
                draw_tri(B, 88 + sx, 79 + sy, 16 + sx, 69 - fl + sy, 16 + sx, 89 + fl + sy, P_ORANGE);
                draw_tri(B, 86 + sx, 79 + sy, 22 + sx, 73 + sy,      22 + sx, 85 + sy,      D.fast ? P_GOLD_HI : P_GOLD);
                draw_tri(B, 84 + sx, 79 + sy, 34 + sx, 76 + sy,      34 + sx, 82 + sy,      P_WHITE);
                for (int k = 0; k < 5; k++) {
                    int fx = 24 + k * 14 + ((int)(G.t * 40.0f) % 8);
                    int fy = 79 + ((k & 1) ? -10 : 10) + fl;
                    draw_circle(B, fx + sx, fy + sy, 3, (k & 1) ? P_ORANGE : P_GOLD_HI);
                }
            }
            if (G.phase == PH_FAIL) {
                draw_ground_shadow(B, 42 + sx, GY + sy, 14);
                art_draw_sprite(B, SPR_KENJI_CHARRED, 42 + sx, GY + sy, false);
            } else {
                int kx = (G.beat == 1) ? 54 : 40;
                draw_ground_shadow(B, kx + sx, GY + sy, 15);
                art_draw_sprite(B, G.beat == 1 ? SPR_KENJI_HERO : SPR_KENJI_PANIC,
                                kx + sx, GY + bob + sy, G.beat == 1);
            }
        }
        break;
    }

    default: { /* EP.12: GRAND ANIME FINALE! */
        if (G.phase == PH_SUCCESS) {
            art_draw_sprite(B, SPR_KENJI_SMUG, 54 + sx, 104 + floaty + sy, false);
            art_draw_sprite(B, SPR_LUMI_SMUG,  104 + sx, 104 - floaty + sy, false);
            draw_sparkle(B, 78 + sx, 46 + sy, 6, P_GOLD_HI);
        } else if (G.phase == PH_FAIL) {
            /* Giant green cabbage-leaf parachute comedy fail! */
            int sway = (int)lroundf(sinf(G.t * 4.5f) * 6.0f);
            art_draw_sprite(B, SPR_KENJI_CHUTE, 77 + sway + sx, 110 + sy, false);
        } else {
            art_draw_sprite(B, SPR_LUMI_PANIC, 104 + sx, 92 + floaty + sy, false);
            art_draw_sprite(B, SPR_KENJI_LEAP, 46 + G.beat * 16 + sx, 104 - G.beat * 12 + sy, true);
        }
        break;
    }
    }
}

/* ------------------------------------------------------------------ Non-Overlapping QTE Overlay & Manga HUD */

static void draw_qte_prompt(const band_t *B)
{
    const episode_t *e = &EPISODES[G.ep];
    qte_act_t act = (qte_act_t)e->act[G.beat];
    const char *word = (G.beat == 1 && e->cue_word2) ? e->cue_word2 : e->cue_word;

    /* Shrinking golden/orange/red countdown arc hugging r = 72..74 */
    float remain = 1.0f - D.u;
    uint8_t rc = remain > 0.45f ? P_GOLD : (remain > 0.22f ? P_ORANGE : (D.fast ? P_RED_HI : P_RED));
    draw_arc_rim(B, remain, rc);

    uint8_t fc = D.fast ? P_GOLD_HI : P_GOLD;
    uint8_t bg = D.fast ? P_RED : P_NIGHT_HI;
    uint8_t hi = D.fast ? P_RED_HI : P_BLUE_HI;

    /* Directional flashing arrows hug the circular rim so anime faces stay 100% visible! */
    int py = 27;
    if (act == ACT_UP) {
        draw_tri(B, LC, 20, LC - 11, 32, LC + 11, 32, P_INK);
        draw_tri(B, LC, 22, LC - 8,  31, LC + 8,  31, fc);
        py = 34;
    } else if (act == ACT_DOWN) {
        draw_tri(B, LC, 127, LC - 11, 115, LC + 11, 115, P_INK);
        draw_tri(B, LC, 125, LC - 8,  116, LC + 8,  116, fc);
        py = 27;
    } else if (act == ACT_LEFT) {
        draw_tri(B, 10, LC, 24, LC - 11, 24, LC + 11, P_INK);
        draw_tri(B, 12, LC, 23, LC - 8,  23, LC + 8,  fc);
        py = 27;
    } else if (act == ACT_RIGHT) {
        draw_tri(B, LW - 10, LC, LW - 24, LC - 11, LW - 24, LC + 11, P_INK);
        draw_tri(B, LW - 12, LC, LW - 23, LC - 8,  LW - 23, LC + 8,  fc);
        py = 27;
    } else {
        /* Pulsing golden target ring near center-left action zone */
        int rr = 14 + (D.fast ? 3 : 0);
        draw_ring(B, 68, 76, rr + 1, P_INK);
        draw_ring(B, 68, 76, rr,     fc);
        draw_ring(B, 68, 76, rr - 2, P_WHITE);
        py = 27;
    }

    int tw = text_width(word, 1) + 12;
    draw_pill(B, LC - tw / 2, py, tw, 13, bg, fc, hi);
    draw_text_outline(B, word, LC - text_width(word, 1) / 2, py + 3, P_WHITE, P_INK, 1);
}

static void draw_play_hud(const band_t *B)
{
    const episode_t *e = &EPISODES[G.ep];

    /* Top compact pixel hearts + EP tag strictly inside top circular arc (y=11..18) */
    if (!G.gag_preview) {
        for (int i = 0; i < 3; i++) draw_heart(B, 46 + i * 9, 11, i < G.hearts);
        char buf[16];
        snprintf(buf, sizeof(buf), "EP.%d", G.ep + 1);
        draw_text_outline(B, buf, 78, 11, P_GOLD_HI, P_INK, 1);
    }

    /* Bold anime comic SFX burst during Success / Fail! */
    if (G.phase == PH_SUCCESS) {
        int sw = text_width(e->win_sfx, 2);
        draw_text_bold_outline(B, e->win_sfx, LC - sw / 2, 23,
                               D.fast ? P_GOLD_HI : P_GOLD, P_WHITE, P_INK, 2);
    } else if (G.phase == PH_FAIL) {
        int sw = text_width(e->fail_sfx, 2);
        draw_text_bold_outline(B, e->fail_sfx, LC - sw / 2, 23,
                               D.fast ? P_RED_HI : P_PINK, P_WHITE, P_INK, 2);
    }

    /* Bottom Manga Speech-Bubble Caption (cream paper + bold ink frame, strictly inside r<=70) */
    const char *sub = (G.phase == PH_SETUP)   ? e->setup_line :
                      (G.phase == PH_SUCCESS) ? e->win_line :
                      (G.phase == PH_FAIL)    ? e->fail_line : NULL;
    if (sub) {
        int tw = text_width(sub, 1) + 10;
        if (tw > 122) tw = 122;
        uint8_t ac = (G.phase == PH_FAIL) ? P_PINK : (G.phase == PH_SUCCESS ? P_GOLD : P_CYAN);
        draw_manga_bubble(B, LC - tw / 2, 113, tw, 13, ac);
        draw_text(B, sub, LC - text_width(sub, 1) / 2, 116, P_INK, 1);
    }

    if (G.phase == PH_QTE) draw_qte_prompt(B);

    if (G.toast_t > 0 && G.toast[0]) {
        draw_text_center(B, G.toast, 130, G.toast_col, 1);
    } else if (G.phase == PH_QTE) {
        draw_text_center(B, "SWIPE OR TAP!", 131, P_GOLD_HI, 1);
    }

    /* Crisp white impact flash frame */
    if (G.flash_t > 0.10f) {
        for (int y = B->y0; y < B->y1; y++)
            if ((y & 1) == 0) fill_rect(B, 0, y, LW, 1, P_WHITE);
    }
}

/* Classic Japanese Anime Episode Eyecatch Card! */
static void draw_card(const band_t *B)
{
    const episode_t *e = &EPISODES[G.ep];
    blit_cached_bg(B, true);
    draw_speedlines(B, G.t * 5.0f, P_CYAN_HI, 16);

    char buf[36];
    snprintf(buf, sizeof(buf), "CH.%d  EPISODE %d", e->chapter, G.ep + 1);
    draw_text_center(B, buf, 40, P_GOLD_HI, 1);
    draw_manga_bubble(B, 18, 54, 119, 28, P_PINK);
    draw_text_outline(B, e->title, LC - text_width(e->title, 1) / 2, 65, P_INK, P_WHITE, 1);
    draw_text_center(B, e->nbeats > 1 ? "2-HIT BOSS COMBO!" : "GET READY!!", 92, P_GOLD_HI, 1);
}

/* ------------------------------------------------------------------ Screens (Title, Episodes, Gags, Ending) */

static void draw_title(const band_t *B)
{
    /* Full-bleed pixel-art anime Key Visual (Hero Kenji + Goddess Lumi + Red Dragon!) */
    blit_cached_bg(B, false);
    draw_bg_atmosphere(B, ART_BG_TITLE);
    draw_sparkle(B, 42, 42, D.blink ? 5 : 3, P_WHITE);

    /* Bold floating anime arcade logo ("HERO STORY") in the open blue sky — zero ugly black box! */
    int w1 = text_width("HERO", 2);
    int w2 = text_width("STORY", 2);
    draw_text_bold_outline(B, "HERO",  LC - w1 / 2, 13, P_GOLD,   P_GOLD_HI, P_INK, 2);
    draw_text_bold_outline(B, "STORY", LC - w2 / 2, 29, P_RED_HI, P_WHITE,   P_INK, 2);

    /* Sleek cel-shaded anime pill buttons at bottom (same hitboxes as game.c!) */
    draw_pill(B, 26, 112, 48, 16, P_BLUE, P_CYAN_HI, P_BLUE_HI);
    draw_text_outline(B, "STORY", 35, 117, P_WHITE, P_INK, 1);
    draw_pill(B, 80, 112, 49, 16, P_RED, P_GOLD_HI, P_RED_HI);
    draw_text_outline(B, "PLAY!", 90, 117, P_WHITE, P_INK, 1);
    draw_text_center(B, "ANIME COMEDY QTE", 132, P_CREAM, 1);
}

static void draw_ep_select(const band_t *B)
{
    blit_cached_bg(B, true);
    const episode_t *e = &EPISODES[G.sel_ep];
    bool locked = G.sel_ep > G.save.unlocked;
    char buf[32];

    draw_text_center(B, "EPISODE SELECT", 12, P_GOLD_HI, 1);
    if (G.save.cleared) {
        draw_text_center(B, G.save.turbo ? "[TURBO 2X ON]" : "[NORMAL MODE]", 23, P_CYAN_HI, 1);
    } else {
        snprintf(buf, sizeof(buf), "GAGS: %d/12", story_gags_count());
        draw_text_center(B, buf, 23, P_SAKURA, 1);
    }

    draw_pill(B, 24, 36, 107, 68, P_NIGHT_HI, locked ? P_GREY : P_GOLD, P_BLUE_DK);
    snprintf(buf, sizeof(buf), "CH.%d  EP.%d/12", e->chapter, G.sel_ep + 1);
    draw_text_center(B, buf, 42, P_CYAN_HI, 1);
    draw_text_center(B, locked ? "???" : e->title, 56, locked ? P_GREY : P_WHITE, 1);
    if (!locked) {
        draw_text_center(B, e->nbeats > 1 ? "BOSS COMBO!" : "COMEDY SCENE", 72, P_GOLD, 1);
        bool gag = (G.save.gags_seen & (1u << G.sel_ep)) != 0;
        draw_text_center(B, gag ? "GAG: FOUND!" : "GAG: ???", 86, gag ? P_SAKURA : P_GREY, 1);
    } else {
        draw_text_center(B, "LOCKED", 76, P_RED_HI, 1);
    }

    draw_text_outline(B, "<", 11, 64, P_GOLD_HI, P_INK, 2);
    draw_text_outline(B, ">", LW - 21, 64, P_GOLD_HI, P_INK, 2);

    draw_pill(B, 26, 112, 48, 16, P_PURPLE, P_PINK, P_PURPLE_HI);
    draw_text_outline(B, "GAGS", 38, 117, P_WHITE, P_INK, 1);
    draw_pill(B, 80, 112, 49, 16, locked ? P_DGREY : P_GREEN_DK, locked ? P_GREY : P_GREEN_HI,
              locked ? P_GREY : P_GREEN);
    draw_text_outline(B, locked ? "LOCK" : "WATCH", 90, 117, P_WHITE, P_INK, 1);
    if (G.toast_t > 0) draw_text_center(B, G.toast, 132, G.toast_col, 1);
}

static void draw_gag_gallery(const band_t *B)
{
    blit_cached_bg(B, true);
    const episode_t *e = &EPISODES[G.sel_ep];
    bool seen = (G.save.gags_seen & (1u << G.sel_ep)) != 0;
    char buf[32];

    draw_text_center(B, "FAIL GAG REEL", 12, P_SAKURA, 1);
    snprintf(buf, sizeof(buf), "COLLECTED %d/12", story_gags_count());
    draw_text_center(B, buf, 23, P_GOLD_HI, 1);

    draw_pill(B, 24, 38, 107, 64, P_CASTLE_DK, seen ? P_PINK : P_DGREY, P_CASTLE);
    snprintf(buf, sizeof(buf), "GAG #%d", G.sel_ep + 1);
    draw_text_center(B, buf, 45, P_CYAN_HI, 1);
    draw_text_center(B, seen ? e->gag_name : "UNDISCOVERED", 60, seen ? P_GOLD_HI : P_GREY, 1);
    draw_text_center(B, seen ? e->fail_sfx : "FAIL EP TO SEE!", 78, seen ? P_WHITE : P_GREY, 1);

    draw_text_outline(B, "<", 11, 64, P_SAKURA, P_INK, 2);
    draw_text_outline(B, ">", LW - 21, 64, P_SAKURA, P_INK, 2);

    draw_pill(B, 26, 112, 48, 16, P_DGREY, P_SILVER, P_GREY);
    draw_text_outline(B, "BACK", 38, 117, P_WHITE, P_INK, 1);
    draw_pill(B, 80, 112, 49, 16, seen ? P_PINK_DK : P_DGREY, seen ? P_PINK : P_GREY,
              seen ? P_PINK : P_GREY);
    draw_text_outline(B, "PLAY", 92, 117, P_WHITE, P_INK, 1);
    if (G.toast_t > 0) draw_text_center(B, G.toast, 132, G.toast_col, 1);
}

static void draw_gameover(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_HI);
    draw_speedlines(B, G.t * 3.0f, P_RED_DK, 14);
    art_draw_sprite(B, SPR_KENJI_DIZZY, LC, 94, false);
    int kw = text_width("KO'D!!", 2);
    draw_text_bold_outline(B, "KO'D!!", LC - kw / 2, 16, P_RED_HI, P_WHITE, P_INK, 2);
    draw_text_center(B, "LUMI: TRY AGAIN!", 96, P_LUMI_HI, 1);

    draw_pill(B, 26, 108, 48, 16, P_DGREY, P_SILVER, P_GREY);
    draw_text_outline(B, "LIST", 38, 113, P_WHITE, P_INK, 1);
    draw_pill(B, 80, 108, 49, 16, P_RED, P_GOLD_HI, P_RED_HI);
    draw_text_outline(B, "RETRY", 90, 113, P_WHITE, P_INK, 1);
}

static void draw_ending(const band_t *B)
{
    /* Full-bleed emotional anime sunset finale illustration (Kenji + Lumi + Baby Dragon + Airship!) */
    blit_cached_bg(B, false);
    draw_bg_atmosphere(B, ART_BG_ENDING);

    int tw = text_width("THE END!!", 2);
    draw_text_bold_outline(B, "THE END!!", LC - tw / 2, 21, P_GOLD, P_WHITE, P_INK, 2);
    static const char *const RK[5] = {"C", "C", "B", "A", "S"};
    int r = (G.fails_run == 0) ? 4 : (G.fails_run <= 2 ? 3 : (G.fails_run <= 5 ? 2 : 1));
    char buf[28];
    snprintf(buf, sizeof(buf), "RANK %s  %d", RK[r], G.score);
    draw_text_center(B, buf, 40, P_CYAN_HI, 1);

    draw_manga_bubble(B, 26, 112, 103, 14, P_GOLD);
    draw_text(B, "TURBO MODE OPEN!", LC - text_width("TURBO MODE OPEN!", 1) / 2, 116, P_INK, 1);
    draw_text_center(B, "TAP TO CONTINUE", 130, P_WHITE, 1);
}

static void draw_pause(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_HI);
    draw_text_center(B, "PAUSED", 14, P_GOLD_HI, 1);
    static const char *const SND[3] = {"SOUND: OFF", "SOUND: LOW", "SOUND: ON"};
    const char *rows[4] = {"RESUME", "EPISODES", "FAIL GAG REEL", SND[G.save.sound % 3]};
    for (int i = 0; i < 4; i++) {
        int y = 34 + i * 20;
        draw_pill(B, 24, y, 107, 16, i == 0 ? P_GREEN_DK : P_NIGHT_LO,
                  i == 0 ? P_GREEN_HI : P_SILVER, i == 0 ? P_GREEN : P_CASTLE_HI);
        draw_text_outline(B, rows[i], LC - text_width(rows[i], 1) / 2, y + 4, P_WHITE, P_INK, 1);
    }
    int y4 = 34 + 4 * 20;
    draw_pill(B, 24, y4, 51, 16, P_BLUE_DK, P_CYAN_HI, P_BLUE);
    draw_text_outline(B, "CO-OP", 34, y4 + 4, P_WHITE, P_INK, 1);
    draw_pill(B, 80, y4, 51, 16, P_CASTLE, P_GOLD_HI, P_CASTLE_HI);
    draw_text_outline(B, "LOBBY", 90, y4 + 4, P_GOLD_HI, P_INK, 1);
    draw_text_center(B, "HOLD PWR: OFF", 136, P_SILVER, 1);
}

static void draw_mp_menu(const band_t *B)
{
    fill_rect(B, 0, B->y0, LW, B->y1 - B->y0, P_NIGHT_HI);
    draw_text_center(B, "DUO CO-OP", 14, P_CYAN_HI, 1);
    draw_text_center(B, mp_state_str(), 25, G.mp.linked ? P_GREEN_HI : P_GOLD_HI, 1);
    static const char *const L[5] = {"AUTO LINK", "HOST (KENJI)", "JOIN (LUMI)", "OFF (SOLO)", "BACK"};
    for (int i = 0; i < 5; i++) {
        int y = 38 + i * 20;
        draw_pill(B, 24, y, 107, 16, i == 4 ? P_CASTLE : P_NIGHT_LO,
                  i == 4 ? P_GOLD_HI : P_CYAN, i == 4 ? P_CASTLE_HI : P_BLUE_DK);
        draw_text_outline(B, L[i], LC - text_width(L[i], 1) / 2, y + 4, P_WHITE, P_INK, 1);
    }
}

void draw_band(const band_t *B)
{
    switch (G.mode) {
    case MODE_TITLE:       draw_title(B); break;
    case MODE_EP_SELECT:   draw_ep_select(B); break;
    case MODE_GAG_GALLERY: draw_gag_gallery(B); break;
    case MODE_PLAY:
        if (G.phase == PH_CARD) draw_card(B);
        else { draw_episode_scene(B); draw_play_hud(B); }
        break;
    case MODE_GAMEOVER:    draw_gameover(B); break;
    case MODE_ENDING:      draw_ending(B); break;
    case MODE_PAUSE:       draw_pause(B); break;
    case MODE_MP_MENU:     draw_mp_menu(B); break;
    }
}

// BOTANICA 3D — Luxury Modern Non-Retro Frosted-Glass HUD & Anti-Aliased Vector Icons (464x464).
#include "game_int.h"

#include <math.h>
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* ---------------- Crisp Anti-Aliased Vector Icons inside Frosted Glass Buttons ---------------- */

static void draw_icon_water(const band_t *B, float cx, float cy, uint16_t col, uint8_t alpha)
{
    /* Sculpted teardrop: lower circle + tapered upper peak + pinpoint white highlight */
    e3d_fill_circle_aa(B, cx, cy + 4.5f, 8.2f, col, alpha);
    e3d_draw_line_aa(B, cx, cy - 11.0f, cx - 6.8f, cy + 2.5f, 3.4f, col, alpha);
    e3d_draw_line_aa(B, cx, cy - 11.0f, cx + 6.8f, cy + 2.5f, 3.4f, col, alpha);
    e3d_fill_circle_aa(B, cx, cy - 1.5f, 4.6f, col, alpha);
    e3d_fill_circle_aa(B, cx - 2.8f, cy + 3.0f, 2.2f, e3d_rgb565(255, 255, 255), (uint8_t)(alpha * 220 >> 8));
}

static void draw_icon_sun(const band_t *B, float cx, float cy, uint16_t col, uint8_t alpha)
{
    e3d_fill_circle_aa(B, cx, cy, 5.8f, col, alpha);
    for (int i = 0; i < 8; i++) {
        float a = (float)i * (float)(M_PI / 4.0);
        float c = cosf(a), s = sinf(a);
        e3d_draw_line_aa(B, cx + c * 9.0f, cy + s * 9.0f, cx + c * 13.0f, cy + s * 13.0f,
                         2.1f, col, alpha);
    }
}

static void draw_icon_feed(const band_t *B, float cx, float cy, uint16_t col, uint8_t alpha)
{
    /* Graceful botanical sprout leaf + golden nutrient sparkle */
    e3d_draw_line_aa(B, cx - 7.5f, cy + 9.0f, cx + 6.5f, cy - 7.5f, 2.4f, col, alpha);
    e3d_draw_line_aa(B, cx - 5.5f, cy + 4.0f, cx - 6.5f, cy - 4.5f, 3.2f, col, alpha);
    e3d_draw_line_aa(B, cx - 6.5f, cy - 4.5f, cx + 6.5f, cy - 7.5f, 3.2f, col, alpha);
    e3d_draw_line_aa(B, cx - 2.0f, cy + 6.5f, cx + 6.5f, cy + 2.0f, 3.2f, col, alpha);
    e3d_draw_line_aa(B, cx + 6.5f, cy + 2.0f, cx + 6.5f, cy - 7.5f, 3.2f, col, alpha);
    /* Tiny golden sparkle accent */
    uint16_t gold = e3d_rgb565(255, 224, 118);
    e3d_draw_line_aa(B, cx - 9.0f, cy - 8.5f, cx - 5.0f, cy - 8.5f, 1.8f, gold, alpha);
    e3d_draw_line_aa(B, cx - 7.0f, cy - 10.5f, cx - 7.0f, cy - 6.5f, 1.8f, gold, alpha);
}

static void draw_icon_mist(const band_t *B, float cx, float cy, uint16_t col, uint8_t alpha)
{
    /* Fine mist spray cloud: delicate arc + 6 shimmering micro-droplets */
    e3d_draw_arc_aa(B, cx - 9.0f, cy + 3.0f, 10.0f, 2.0f, -55.0f, 25.0f, col, alpha);
    e3d_fill_circle_aa(B, cx + 4.0f, cy - 8.5f, 2.1f, col, alpha);
    e3d_fill_circle_aa(B, cx + 9.5f, cy - 4.5f, 2.4f, col, alpha);
    e3d_fill_circle_aa(B, cx + 5.5f, cy + 0.5f, 2.0f, col, alpha);
    e3d_fill_circle_aa(B, cx + 10.5f, cy + 4.5f, 2.3f, col, alpha);
    e3d_fill_circle_aa(B, cx + 3.5f, cy + 8.0f, 1.9f, col, alpha);
    e3d_fill_circle_aa(B, cx - 7.5f, cy + 3.5f, 2.6f, e3d_rgb565(255, 255, 255), (uint8_t)(alpha * 220 >> 8));
}

static void draw_icon_prune(const band_t *B, float cx, float cy, uint16_t col, uint8_t alpha)
{
    /* Sleek minimalist botanical shears icon when a dry leaf is ready to prune */
    e3d_draw_line_aa(B, cx - 7.0f, cy - 8.5f, cx + 7.5f, cy + 6.0f, 2.4f, col, alpha);
    e3d_draw_line_aa(B, cx + 7.0f, cy - 8.5f, cx - 7.5f, cy + 6.0f, 2.4f, col, alpha);
    e3d_stroke_circle_aa(B, cx - 6.5f, cy + 8.0f, 3.4f, 1.8f, col, alpha);
    e3d_stroke_circle_aa(B, cx + 6.5f, cy + 8.0f, 3.4f, 1.8f, col, alpha);
}

/* ---------------- Title Overlay ---------------- */

static void draw_title_hud(const band_t *B)
{
    uint16_t white = e3d_rgb565(252, 254, 250);
    uint16_t soft  = e3d_rgb565(216, 236, 224);
    uint16_t glass = e3d_rgb565(16, 24, 22);
    uint16_t rim   = e3d_rgb565(226, 240, 232);

    /* Large crisp title pill strictly inside circular safe zone */
    if (B->y1 > 38 && B->y0 < 126) {
        e3d_fill_rrect_aa(B, 92.0f, 44.0f, 372.0f, 120.0f, 26.0f, glass, 166);
        e3d_stroke_rrect_aa(B, 92.0f, 44.0f, 372.0f, 120.0f, 26.0f, 1.5f, rim, 112);
        e3d_text_center(B, VIEW_CX, 49, "BOTANICA", 3, white, 252, true);
        e3d_text_center(B, VIEW_CX, 90, "3D LIVING PLANT", 2, soft, 238, true);
    }

    /* Sleek large frosted-glass primary CTA button */
    if (B->y1 > 332) {
        float pulse = 0.5f + 0.5f * sinf(G.time * 3.0f);
        e3d_fill_rrect_aa(B, 132.0f, 338.0f, 332.0f, 392.0f, 27.0f, glass, 198);
        e3d_stroke_rrect_aa(B, 132.0f, 338.0f, 332.0f, 392.0f, 27.0f, 2.0f,
                            e3d_rgb565(132, 236, 174), (uint8_t)(140 + (int)(85.0f * pulse)));
        e3d_text_center(B, VIEW_CX, 350, "T E N D", 3, white, 254, true);

        /* Readable scale-2 gyro & tap hint inside circular safe bezel */
        e3d_text_center(B, VIEW_CX, 402, "TILT * TAP WATER", 2, white, 224, true);
    }
}

/* ---------------- Live Play HUD ---------------- */

static void draw_play_hud(const band_t *B)
{
    const plant_slot_t *sl = &G.slots[G.species % SPECIES_COUNT];
    uint16_t glass = e3d_rgb565(16, 24, 22);
    uint16_t rim   = e3d_rgb565(228, 242, 236);
    uint16_t white = e3d_rgb565(250, 252, 250);

    /* 1. Three whisper-thin smooth anti-aliased curved bezel meters hugging the AMOLED edge */
    uint16_t track = e3d_rgb565(14, 20, 18);

    /* Left arc: Hydration / WATER (148 deg .. 212 deg, fills upward from bottom -> top) */
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 5.2f, 148.0f, 212.0f, track, 118);
    float w_span = 64.0f * clampf(sl->water, 0.02f, 1.0f);
    uint16_t col_w = sl->water < 0.24f ? e3d_rgb565(255, 168, 92) : e3d_rgb565(76, 216, 255);
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 4.4f, 148.0f, 148.0f + w_span, col_w, 235);

    /* Right arc: Nutrients / Vitality (-32 deg .. +32 deg, fills upward from +32 -> -32) */
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 5.2f, -32.0f, 32.0f, track, 118);
    float n_span = 64.0f * clampf(sl->nutrients, 0.02f, 1.0f);
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 4.4f, 32.0f - n_span, 32.0f,
                    e3d_rgb565(94, 232, 152), 235);

    /* Top arc: Continuous Growth Progress (242 deg .. 298 deg) */
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 4.8f, 242.0f, 298.0f, track, 118);
    float g_span = 56.0f * clampf(G.vis_growth, 0.02f, 1.0f);
    e3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 223.0f, 4.2f, 242.0f, 242.0f + g_span,
                    e3d_rgb565(252, 216, 120), 235);

    /* 2. Top Crisp Large-Text Frosted Glass Status Pill (scale 2 = 22 px tall, tap for Studio menu) */
    if (B->y1 > 28 && B->y0 < 126) {
        e3d_fill_rrect_aa(B, 96.0f, 34.0f, 368.0f, 74.0f, 20.0f, glass, 182);
        e3d_stroke_rrect_aa(B, 96.0f, 34.0f, 368.0f, 74.0f, 20.0f, 1.4f, rim, 106);

        char hdr[40];
        snprintf(hdr, sizeof(hdr), "%s %d%%",
                 botany_species_name((plant_species_t)G.species),
                 (int)(sl->growth * 100.0f + 0.5f));
        e3d_text_center(B, VIEW_CX - 10, 44, hdr, 2, white, 250, true);

        /* Crisp 3-dot studio menu indicator on right of pill */
        for (int d = -1; d <= 1; d++) {
            e3d_fill_circle_aa(B, 348.0f, 54.0f + d * 5.5f, 2.0f, rim, 215);
        }

        /* Floating care toast / stage celebration banner (scale 2 = 22 px tall!) */
        if (G.toast_t > 0.0f) {
            float ta = clampf(G.toast_t * 1.8f, 0.0f, 1.0f);
            e3d_fill_rrect_aa(B, 82.0f, 82.0f, 382.0f, 118.0f, 18.0f, glass, (uint8_t)(192 * ta));
            e3d_stroke_rrect_aa(B, 82.0f, 82.0f, 382.0f, 118.0f, 18.0f, 1.3f,
                                e3d_rgb565(248, 224, 146), (uint8_t)(175 * ta));
            e3d_text_center(B, VIEW_CX, 90, G.toast, 2, e3d_rgb565(255, 246, 212), (uint8_t)(250 * ta), true);
        }
    }

    /* 3. Four Sleek Frosted-Glass Circular Care Buttons along Lower Arc */
    if (B->y1 > 320) {
        const uint16_t ACC[4] = {
            e3d_rgb565(82, 218, 255),  /* Water cyan */
            e3d_rgb565(255, 214, 102), /* Sun gold */
            e3d_rgb565(104, 236, 152), /* Nutrients emerald */
            sl->wither_idx >= 0 ? e3d_rgb565(255, 192, 92) : e3d_rgb565(176, 240, 255), /* Mist / Prune */
        };
        for (int i = 0; i < 4; i++) {
            float bx, by, br;
            hud_action_btn_pos(i, &bx, &by, &br);
            if ((float)B->y1 < by - br - 6.0f || (float)B->y0 > by + br + 6.0f) continue;

            float fl = G.btn_flash[i];
            /* Translucent frosted glass circle + highlight ring */
            e3d_fill_circle_aa(B, bx, by, br, glass, (uint8_t)(176 + (int)(45.0f * fl)));
            if (fl > 0.02f) {
                e3d_fill_circle_aa(B, bx, by, br - 2.0f, ACC[i], (uint8_t)(95.0f * fl));
            }
            e3d_stroke_circle_aa(B, bx, by, br, 1.5f + fl * 1.4f,
                                 fl > 0.05f ? ACC[i] : rim,
                                 (uint8_t)(108 + (int)(135.0f * fl)));

            /* Crisp anti-aliased vector icon */
            if (i == 0) draw_icon_water(B, bx, by, ACC[0], 242);
            else if (i == 1) draw_icon_sun(B, bx, by, ACC[1], 242);
            else if (i == 2) draw_icon_feed(B, bx, by, ACC[2], 242);
            else if (sl->wither_idx >= 0) draw_icon_prune(B, bx, by, ACC[3], 246);
            else draw_icon_mist(B, bx, by, ACC[3], 242);
        }
    }
}

/* ---------------- Botanical Studio Drawer Overlay (SCR_MENU) ---------------- */

static void draw_menu_hud(const band_t *B)
{
    const plant_slot_t *sl = &G.slots[G.species % SPECIES_COUNT];
    uint16_t glass = e3d_rgb565(14, 20, 20);
    uint16_t card  = e3d_rgb565(24, 34, 32);
    uint16_t rim   = e3d_rgb565(214, 232, 224);
    uint16_t white = e3d_rgb565(250, 252, 250);
    uint16_t mint  = e3d_rgb565(126, 242, 180);
    uint16_t gold  = e3d_rgb565(252, 218, 126);
    uint16_t coral = e3d_rgb565(252, 156, 138);

    if (B->y1 < 54 || B->y0 > 414) return;

    e3d_fill_rrect_aa(B, 68.0f, 60.0f, 396.0f, 406.0f, 26.0f, glass, 228);
    e3d_stroke_rrect_aa(B, 68.0f, 60.0f, 396.0f, 406.0f, 26.0f, 1.6f, rim, 134);

    e3d_text_center(B, VIEW_CX, 68, "STUDIO", 2, gold, 250, true);
    e3d_draw_line_aa(B, 96.0f, 94.0f, 368.0f, 94.0f, 1.1f, rim, 72);

    static const char *const LNAMES[STUDIO_COUNT] = {"MORNING", "GOLDEN", "ZEN", "GROW LAMP"};
    const char *labels[6] = {"PLANT", "POT", "LIGHT", "GYRO", "REPLANT", "EXIT"};
    const char *vals[6]   = {
        botany_species_name((plant_species_t)G.species),
        botany_pot_name((plant_pot_t)sl->pot),
        LNAMES[G.studio % STUDIO_COUNT],
        G.gyro_on ? "ON" : "TOUCH",
        "SEED",
        "LIBRARY",
    };
    const uint16_t vcols[6] = {mint, mint, gold, mint, coral, coral};

    for (int i = 0; i < 6; i++) {
        float y0 = 100.0f + i * 40.0f;
        float y1 = y0 + 34.0f;
        if ((float)B->y1 < y0 - 2.0f || (float)B->y0 > y1 + 2.0f) continue;

        e3d_fill_rrect_aa(B, 82.0f, y0, 382.0f, y1, 12.0f, card, 198);
        e3d_stroke_rrect_aa(B, 82.0f, y0, 382.0f, y1, 12.0f, 1.0f, rim, 68);

        int ty = (int)y0 + 7;
        e3d_text(B, 94, ty, labels[i], 2, white, 246, false);
        int vw = e3d_text_width(vals[i], 2);
        e3d_text(B, 370 - vw, ty, vals[i], 2, vcols[i], 252, false);
    }

    /* Large crisp Resume pill */
    e3d_fill_rrect_aa(B, 134.0f, 348.0f, 330.0f, 394.0f, 23.0f, e3d_rgb565(34, 66, 52), 226);
    e3d_stroke_rrect_aa(B, 134.0f, 348.0f, 330.0f, 394.0f, 23.0f, 1.6f, mint, 198);
    e3d_text_center(B, VIEW_CX, 361, "RESUME", 2, white, 254, true);
}

void draw_hud_band(const band_t *B)
{
    if (G.scr == SCR_TITLE) draw_title_hud(B);
    else if (G.scr == SCR_PLAY) draw_play_hud(B);
    else draw_menu_hud(B);
}

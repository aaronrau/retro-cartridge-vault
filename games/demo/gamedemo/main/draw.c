// GAME DEMO v2 — Native 464x464 Luxury Frosted-Glass HUD & Interactive Demo Deck (Strictly Inside Bezel).
#include "game_int.h"

#include <math.h>
#include <stdio.h>

static uint16_t scene_accent_color(void)
{
    if (G.scene == SCENE_AURELIA) {
        static const uint8_t C[6][3] = {
            {170, 224, 255}, {255, 210, 108}, {255, 84, 96},
            {112, 208, 255}, {92, 232, 255},  {96, 245, 168}
        };
        int m = G.save.mat_aurelia % 6;
        return r3d_rgb565(C[m][0], C[m][1], C[m][2]);
    }
    if (G.scene == SCENE_TOURB) {
        static const uint8_t C[6][3] = {
            {180, 225, 255}, {255, 208, 108}, {255, 76, 88},
            {112, 208, 255}, {92, 232, 255},  {96, 245, 168}
        };
        int m = G.save.mat_car % 6;
        return r3d_rgb565(C[m][0], C[m][1], C[m][2]);
    }
    if (G.scene == SCENE_EARTH) return r3d_rgb565(96, 198, 255);
    return r3d_rgb565(255, 212, 118);
}

void draw_hud_band(const band_t *B)
{
    if (!G.save.show_hud) return;

    uint16_t glass  = r3d_rgb565(10, 14, 22);
    uint16_t rim    = r3d_rgb565(188, 210, 236);
    uint16_t white  = r3d_rgb565(250, 252, 255);
    uint16_t accent = scene_accent_color();

    /* Whisper-thin metallic bezel accent arcs along top & bottom circular rim */
    r3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 226.0f, 2.4f, 246.0f, 294.0f, accent, 140);
    r3d_draw_arc_aa(B, VIEW_CX, VIEW_CY, 226.0f, 2.4f,  66.0f, 114.0f, rim,    90);

    /* 1. Top Sleek Frosted-Glass Title Pill: x=[116, 348], y=[34, 80] (r <= 199 < 218!) */
    if (B->y1 > 30 && B->y0 < 84) {
        r3d_fill_rrect_aa(B, 116.0f, 34.0f, 348.0f, 80.0f, 23.0f, glass, 174);
        r3d_stroke_rrect_aa(B, 116.0f, 34.0f, 348.0f, 80.0f, 23.0f, 1.4f, rim, 96);
        r3d_text_center(B, VIEW_CX, 40, game_scene_name(G.scene), 2, white, 250, true);

        char sub[40];
        int fps_i = (int)(G.fps + 0.5f);
        if (G.scene == SCENE_AURELIA) {
            snprintf(sub, sizeof(sub), "%s * %d FPS", game_mat_name(G.save.mat_aurelia), fps_i);
        } else if (G.scene == SCENE_TOURB) {
            snprintf(sub, sizeof(sub), "%s * %d FPS", game_mat_name(G.save.mat_car), fps_i);
        } else if (G.scene == SCENE_EARTH) {
            snprintf(sub, sizeof(sub), "464P GLOBE * %d FPS", fps_i);
        } else {
            snprintf(sub, sizeof(sub), "464P PBR * %d FPS", fps_i);
        }
        r3d_text_center(B, VIEW_CX, 64, sub, 1, accent, 236, false);
    }

    /* 2. Subtle ephemeral interaction hint (fades out cleanly after 4.0s!) */
    if (G.hint_t > 0.05f && B->y1 > 362 && B->y0 < 388) {
        float alpha_f = G.hint_t < 1.0f ? G.hint_t : 1.0f;
        uint8_t a = (uint8_t)(alpha_f * 205.0f);
        const char *hint = "TAP: FINISH * DRAG: ORBIT";
        if (G.scene == SCENE_EARTH)      hint = "DRAG: SPIN * TAP: SUN";
        else if (G.scene == SCENE_TOURB) hint = "TAP: CASE * DRAG: TILT";
        else if (G.scene == SCENE_ORBS)  hint = "TAP: PULSE * DRAG: ORBIT";
        r3d_text_center(B, VIEW_CX, 370, hint, 1, white, a, true);
    }

    /* 3. Bottom Sleek 4-World Glass Selector Pill: x=[138, 326], y=[392, 428] (r <= 194 < 218!) */
    if (B->y1 > 388 && B->y0 < 432) {
        r3d_fill_rrect_aa(B, 138.0f, 392.0f, 326.0f, 428.0f, 18.0f, glass, 176);
        r3d_stroke_rrect_aa(B, 138.0f, 392.0f, 326.0f, 428.0f, 18.0f, 1.4f, rim, 94);

        static const float DOT_X[SCENE_COUNT] = {175.0f, 213.0f, 251.0f, 289.0f};
        for (int i = 0; i < SCENE_COUNT; i++) {
            if (i == (int)G.scene) {
                r3d_fill_rrect_aa(B, DOT_X[i] - 13.0f, 405.0f, DOT_X[i] + 13.0f, 415.0f, 5.0f, accent, 245);
            } else {
                r3d_fill_circle_aa(B, DOT_X[i], 410.0f, 4.4f, rim, 135);
            }
        }
    }
}

void draw_menu_band(const band_t *B)
{
    uint16_t glass  = r3d_rgb565(10, 14, 24);
    uint16_t row_bg = r3d_rgb565(22, 30, 46);
    uint16_t rim    = r3d_rgb565(178, 206, 238);
    uint16_t white  = r3d_rgb565(250, 252, 255);
    uint16_t accent = scene_accent_color();
    uint16_t red    = r3d_rgb565(255, 118, 118);

    /* Darken 3D scene softly behind frosted modal */
    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LW;
        for (int x = gd_xa[y]; x < gd_xb[y]; x++) {
            row[x] = r3d_blend565(row[x], glass, 148);
        }
    }

    /* Main Centered Glass Deck Panel: x=[82, 382], y=[64, 408] */
    r3d_fill_rrect_aa(B, 82.0f, 64.0f, 382.0f, 408.0f, 32.0f, glass, 224);
    r3d_stroke_rrect_aa(B, 82.0f, 64.0f, 382.0f, 408.0f, 32.0f, 1.8f, rim, 135);

    if (B->y1 > 70 && B->y0 < 104) {
        r3d_text_center(B, VIEW_CX, 76, "DEMO DECK", 2, white, 252, true);
    }

    char labels[7][36];
    int active_mat = scenes_active_material();
    snprintf(labels[0], sizeof(labels[0]), "WORLD: %s", game_scene_name(G.scene));
    if (active_mat >= 0) {
        snprintf(labels[1], sizeof(labels[1]), "FINISH: %s", game_mat_name(active_mat));
    } else if (G.scene == SCENE_EARTH) {
        snprintf(labels[1], sizeof(labels[1]), "ORBIT SUN ANGLE");
    } else {
        snprintf(labels[1], sizeof(labels[1]), "TRIGGER LIGHT PULSE");
    }
    snprintf(labels[2], sizeof(labels[2]), "AUTO TOUR: %s", G.save.auto_tour ? "ON" : "OFF");
    snprintf(labels[3], sizeof(labels[3]), "HUD: %s", G.save.show_hud ? "GLASS" : "CINEMA");
    snprintf(labels[4], sizeof(labels[4]), "BRIGHTNESS: %u/5", (unsigned)G.save.brightness);
    snprintf(labels[5], sizeof(labels[5]), "SOUND: %s", G.save.sound_on ? "ON" : "MUTE");
    snprintf(labels[6], sizeof(labels[6]), "BACK TO LIBRARY");

    for (int i = 0; i < 7; i++) {
        float y0 = 110.0f + (float)i * 39.0f;
        float y1 = y0 + 33.0f;
        if (B->y1 <= (int)y0 - 2 || B->y0 >= (int)y1 + 2) continue;

        bool is_hi = (i == 0 || i == 1);
        uint16_t bcol = (i == 6) ? r3d_rgb565(44, 18, 24) : row_bg;
        uint16_t scol = (i == 6) ? red : (is_hi ? accent : rim);
        uint16_t tcol = (i == 6) ? red : (is_hi ? accent : white);

        r3d_fill_rrect_aa(B, 98.0f, y0, 366.0f, y1, 14.0f, bcol, 214);
        r3d_stroke_rrect_aa(B, 98.0f, y0, 366.0f, y1, 14.0f, 1.3f, scol, is_hi || i == 6 ? 170 : 90);
        r3d_text_center(B, VIEW_CX, (int)y0 + 11, labels[i], 1, tcol, 248, false);
    }

    if (B->y1 > 384 && B->y0 < 406) {
        r3d_text_center(B, VIEW_CX, 388, "HOLD PWR 1.5S: POWER OFF", 1, rim, 170, false);
    }
}

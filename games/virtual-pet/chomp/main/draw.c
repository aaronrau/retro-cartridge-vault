// Chomp's pictures: the rig (body, face, hats, conditions), props, the panel, pictograms,
// the edge ring and captions. Draws one band at a time (see gfx.h). Portable C.
#include <stdio.h>
#include <string.h>
#include "game_int.h"
#include "pixfont.h"

/* ------------------------------------------------------------------ captions */

static struct {
    char text[2][160];
    bool dirty;
} s_cap;

typedef struct { char text[28]; int x, y; uint8_t color; } cap_line_t;
static cap_line_t s_lines[6];
static int s_nlines;
static int s_cap_mode = -1;   /* 0 bottom, 1 top, 2 under panel, 3/4 mini-game, 5 under sound choices */
#define s_cap_top (s_cap_mode != 0 && s_cap_mode != 4)

void captions_set(int line, const char *text)
{
    if (line < 0 || line > 1) return;
    plat_lock();
    snprintf(s_cap.text[line], sizeof(s_cap.text[line]), "%s", text ? text : "");
    s_cap.dirty = true;
    plat_unlock();
}

static int row_chars(int y)
{
    int dy = y + PIXFONT_H / 2 - LC, q = (JAR_R - 3) * (JAR_R - 3) - dy * dy;
    if (q <= 0) return 0;
    return (int)((2 * sqrtf((float)q) - 6) / PIXFONT_ADV);
}

/* word-wrap p into rows ys[0..nl), centred; the last row gets "..." if it does not fit */
static void wrap(const char *p, const int *ys, int nl, uint8_t color)
{
    for (int li = 0; li < nl && s_nlines < 6; li++) {
        while (*p == ' ') p++;
        if (!*p) break;
        int maxc = row_chars(ys[li]);
        if (maxc > 26) maxc = 26;
        if (maxc < 4) continue;
        int n = 0, cut = 0;
        while (p[n] && n <= maxc) {
            if (p[n] == ' ') cut = n;
            n++;
        }
        int take = (!p[n] && n <= maxc) ? n : (cut > 0 ? cut : maxc);
        const char *rest = p + take;
        while (*rest == ' ') rest++;
        cap_line_t *l = &s_lines[s_nlines++];
        int k = take;
        if (li == nl - 1 && *rest && k > maxc - 3) k = maxc - 3;
        memcpy(l->text, p, k);
        l->text[k] = 0;
        if (li == nl - 1 && *rest) strcat(l->text, "...");
        l->x = LC - (text_width(l->text) - 1) / 2;
        l->y = ys[li];
        l->color = color;
        p = rest;
    }
}

static void layout_captions(int mode)
{
    char cap[2][160];
    plat_lock();
    memcpy(cap, s_cap.text, sizeof(cap));
    s_cap.dirty = false;
    plat_unlock();
    s_nlines = 0;
    s_cap_mode = mode;
    if (mode == 3 || mode == 4) {   /* mini-game owns top score row */
        static const int S3[3] = {30, 39, 48}, S4[3] = {92, 101, 110};
        wrap(cap[1], mode == 3 ? S3 : S4, 3, C_SAY);
    } else if (mode == 2) {         /* quick food/game tray open at y=31..53: keep caption cleanly below tray */
        static const int S[1] = {56};
        wrap(cap[1], S, 1, C_SAY);
    } else if (mode == 1) {         /* spacious upper sky below minimal top HUD, wide enough for full 17-char phrases */
        if (cap[0][0]) {
            static const int H[1] = {31}, S[2] = {40, 49};
            wrap(cap[0], H, 1, C_HEARD);
            wrap(cap[1], S, 2, C_SAY);
        } else {
            static const int S[2] = {30, 39};
            wrap(cap[1], S, 2, C_SAY);
        }
    } else {                        /* fallback lower zone */
        static const int H[1] = {84}, S[2] = {93, 101};
        wrap(cap[0], H, 1, C_HEARD);
        wrap(cap[1], S, 2, C_SAY);
    }
}

bool captions_top(void) { return true; }

/* ------------------------------------------------------------------ small shapes */

static void fill_tri(const band_t *B, float x0, float y0, float x1, float y1, float x2, float y2, uint8_t c)
{
    float ya = fminf(y0, fminf(y1, y2)), yb = fmaxf(y0, fmaxf(y1, y2));
    int ra = gfx_maxi(B->y0, (int)ceilf(ya - 0.5f)), rb = gfx_mini(B->y1, (int)floorf(yb + 0.5f) + 1);
    float vx[3] = {x0, x1, x2}, vy[3] = {y0, y1, y2};
    for (int y = ra; y < rb; y++) {
        float fy = (float)y, lo = 1e9f, hi = -1e9f;
        for (int e = 0; e < 3; e++) {
            float ax = vx[e], ay = vy[e], bx = vx[(e + 1) % 3], by = vy[(e + 1) % 3];
            if ((fy < fminf(ay, by) - 0.01f) || (fy > fmaxf(ay, by) + 0.01f)) continue;
            float x = fabsf(by - ay) < 0.01f ? fminf(ax, bx) : ax + (fy - ay) * (bx - ax) / (by - ay);
            float x2b = fabsf(by - ay) < 0.01f ? fmaxf(ax, bx) : x;
            lo = fminf(lo, fminf(x, x2b));
            hi = fmaxf(hi, fmaxf(x, x2b));
        }
        if (hi >= lo) hspan(B, y, (int)lroundf(lo), (int)lroundf(hi) + 1, c);
    }
}

static void rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    for (int r = gfx_maxi(y, B->y0); r < gfx_mini(y + h, B->y1); r++) hspan(B, r, x, x + w, c);
}

static void frame(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    rect(B, x, y, w, 1, c);
    rect(B, x, y + h - 1, w, 1, c);
    rect(B, x, y, 1, h, c);
    rect(B, x + w - 1, y, 1, h, c);
}

static const uint8_t HEART[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};

/* ------------------------------------------------------------------ foods and icons */

void draw_food(const band_t *B, int f, int x, int y, int s)
{
    switch (f) {
    case F_DOTS:
        fill_circle(B, x - s / 2, y + s / 3, s / 3 > 0 ? s / 3 : 1, C_DOT);
        fill_circle(B, x + s / 2, y + s / 3, s / 3 > 0 ? s / 3 : 1, C_DOT);
        fill_circle(B, x, y - s / 3, s / 3 > 0 ? s / 3 : 1, C_DOT);
        break;
    case F_SODA:
        rect(B, x - s / 2, y - s + 1, s, 2 * s - 1, C_RED);
        rect(B, x - s / 2, y - s + 1, s, 1, C_GRY);
        rect(B, x - s / 2 + 1, y - 1, s - 2, 2, C_WHITE);
        break;
    case F_CHILI:
        thick_line(B, x - s, y - s / 2, x + s / 2, y + s / 2, s / 3.0f + 0.6f, C_RED);
        thick_line(B, x - s, y - s / 2, x - s - 1, y - s, 0.7f, C_LEAF);
        break;
    case F_BROCCOLI:
        rect(B, x - 1, y, 2, s, C_LEAF_DK);
        fill_circle(B, x - s / 2, y - 1, s / 2, C_LEAF);
        fill_circle(B, x + s / 2, y - 1, s / 2, C_LEAF);
        fill_circle(B, x, y - s / 2 - 1, s / 2, C_LEAF);
        break;
    case F_PANCAKE:
        fill_ellipse(B, x, y, s + 1, s / 2, C_TAN);
        hspan(B, y + s / 2, x - s, x + s + 1, C_BROWN);
        rect(B, x - 1, y - 1, 3, 2, C_LEMON);
        break;
    case F_GUM:
        fill_circle(B, x, y, s, C_PNK);
        fill_circle(B, x - s / 3, y - s / 3, s / 4, C_WHITE);
        break;
    case F_ICE:
        fill_tri(B, x - s / 2.0f, y, x + s / 2.0f, y, x, y + s + 1, C_TAN);
        fill_circle(B, x, y - 1, s / 2 + 1, C_ICE);
        break;
    case F_LEMON:
        fill_ellipse(B, x, y, s, s * 2 / 3, C_LEMON);
        hspan(B, y, x - s - 1, x - s, C_LEMON);
        hspan(B, y, x + s + 1, x + s + 2, C_LEMON);
        break;
    case F_CANDY:
        fill_circle(B, x, y, s / 2 + 1, C_PNK);
        fill_tri(B, x - s / 2.0f, y, x - s - 1.0f, y - s / 2.0f, x - s - 1.0f, y + s / 2.0f, C_HEART);
        fill_tri(B, x + s / 2.0f, y, x + s + 1.0f, y - s / 2.0f, x + s + 1.0f, y + s / 2.0f, C_HEART);
        break;
    case F_POPCORN:
        rect(B, x - s / 2, y, s, s, C_RED);
        rect(B, x - 1, y, 1, s, C_WHITE);
        fill_circle(B, x - 1, y - 1, s / 3 + 1, C_CREAM);
        fill_circle(B, x + 2, y - 1, s / 3, C_CREAM);
        break;
    case F_FRUIT:
        fill_circle(B, x, y, s - 1, C_ORANGE);
        thick_line(B, x, y - s + 1, x + 2, y - s - 1, 0.6f, C_LEAF);
        break;
    default:
        fill_circle(B, x, y, 1, C_DOT);
    }
}

enum { IC_DICE = 200, IC_SPEAKER, IC_BOOK, IC_PARTY, IC_MOON, IC_TILT, IC_HAND, IC_WAVES, IC_BUTTON, IC_BULB, IC_SNOW,
       IC_HEART, IC_EYE, IC_SPIRAL, IC_FLIP, IC_ROLL, IC_SHH, IC_HEAD, IC_ARROW, IC_FOODS, IC_HELP };

static void draw_icon(const band_t *B, int id, int x, int y, int s)
{
    if (id < F_COUNT) { draw_food(B, id, x, y, s); return; }
    switch (id) {
    case IC_FOODS:
        draw_food(B, F_DOTS, x - 2, y + 1, s - 1);
        draw_food(B, F_FRUIT, x + 3, y - 1, s - 2 > 1 ? s - 2 : 2);
        break;
    case IC_DICE:
        frame(B, x - s, y - s, 2 * s, 2 * s, C_ICON);
        fill_circle(B, x - s / 2, y - s / 2, 0, C_ICON);
        fill_circle(B, x + s / 2 - 1, y + s / 2 - 1, 0, C_ICON);
        fill_circle(B, x, y, 0, C_ICON);
        break;
    case IC_SPEAKER:
        rect(B, x - s, y - s / 3, s / 2 + 1, 2 * s / 3 + 1, C_ICON);
        fill_tri(B, x - s / 2.0f, y - s / 3.0f, x + 1.0f, y - (float)s, x + 1.0f, y + (float)s, C_ICON);
        fill_tri(B, x - s / 2.0f, y + s / 3.0f, x + 1.0f, y - (float)s, x + 1.0f, y + (float)s, C_ICON);
        if (G.volume_mode == 0) {
            thick_line(B, x + 3, y - 2, x + s + 2, y + 2, 0.5f, C_RED);
            thick_line(B, x + 3, y + 2, x + s + 2, y - 2, 0.5f, C_RED);
        } else {
            rect(B, x + 3, y - 1, 1, 3, C_ICON);
            if (G.volume_mode == 2) rect(B, x + 5, y - 3, 1, 7, C_ICON);
        }
        break;
    case IC_HELP:   /* a round "?" button */
        fill_circle(B, x, y, s, C_ICON);
        draw_text(B, "?", x - 2, y - 3, C_PANEL);
        break;
    case IC_BOOK:
        rect(B, x - s, y - s + 1, s, 2 * s - 2, C_ICON);
        rect(B, x + 1, y - s + 1, s, 2 * s - 2, C_ICON);
        rect(B, x, y - s + 1, 1, 2 * s - 2, C_PANEL_HI);
        break;
    case IC_PARTY:
        fill_tri(B, x - s * 0.7f, y + s, x + s * 0.7f, y + s, x, y - s, C_HAT);
        fill_circle(B, x, y - s, 1, C_GOLD);
        hspan(B, y + 2, x - 2, x + 3, C_GOLD);
        break;
    case IC_MOON:
        fill_circle(B, x, y, s, C_LEMON);
        fill_circle(B, x + s / 2, y - s / 3, s - 1, C_PANEL);
        break;
    case IC_TILT:
        thick_line(B, x - s, y + s / 2, x + s, y - s / 2, 0.8f, C_ICON);
        fill_tri(B, x + s, y - s / 2.0f - 2, x + s + 2.0f, y - s / 2.0f + 2, x + s - 3.0f, y - s / 2.0f + 1, C_ICON);
        fill_circle(B, x - s / 2, y - 1, 1, C_GOLD);
        break;
    case IC_HAND:
        rect(B, x - 1, y - s, 3, s + 1, C_ICON);
        rect(B, x - s / 2 - 1, y, s + 2, s, C_ICON);
        ring_circle(B, x, y - s, 2, C_CYAN);
        break;
    case IC_WAVES:
        for (int k = -1; k <= 1; k++)
            for (int i = -s; i < s; i++)
                hspan(B, y + k * 3 + ((i / 2) & 1 ? 1 : 0), x + i, x + i + 1, C_ICON);
        break;
    case IC_BUTTON:
        rect(B, x - s, y - 2, 2 * s, 5, C_GRY);
        rect(B, x - s / 2, y - 4, s, 2, C_ICON);
        break;
    case IC_BULB:
        fill_circle(B, x, y - 1, s - 1, C_LEMON);
        rect(B, x - 2, y + s - 2, 4, 3, C_GRY);
        break;
    case IC_SNOW:
        thick_line(B, x - s, y, x + s, y, 0.5f, C_ICE);
        thick_line(B, x, y - s, x, y + s, 0.5f, C_ICE);
        thick_line(B, x - s * 0.7f, y - s * 0.7f, x + s * 0.7f, y + s * 0.7f, 0.5f, C_ICE);
        thick_line(B, x - s * 0.7f, y + s * 0.7f, x + s * 0.7f, y - s * 0.7f, 0.5f, C_ICE);
        break;
    case IC_HEART: blit8(B, x - 3, y - 3, HEART, 7, 6, C_HEART); break;
    case IC_EYE:
        fill_ellipse(B, x, y, s, s * 2 / 3, C_WHITE);
        fill_circle(B, x, y, s / 3 + 1, C_EYE);
        break;
    case IC_SPIRAL:
        for (int i = 0; i < 18; i++) {
            float a = i * 0.7f, r = 0.5f + i * s / 18.0f;
            fill_circle(B, x + (int)lroundf(cosf(a) * r), y + (int)lroundf(sinf(a) * r), 0, C_ICON);
        }
        break;
    case IC_FLIP:
        ring_circle(B, x, y, s - 1, C_ICON);
        hspan(B, y, x - s + 1, x + s, C_GOLD);
        break;
    case IC_ROLL:
        ring_circle(B, x, y, s - 1, C_ICON);
        fill_tri(B, x + s - 1.0f, y - 3.0f, x + s + 2.0f, y, x + s - 3.0f, y + 1.0f, C_ICON);
        break;
    case IC_SHH:
        for (int i = 0; i < 3; i++) fill_circle(B, x - 3 + i * 3, y, 0, C_ICON);
        break;
    case IC_HEAD:
        fill_circle(B, x, y + 1, s - 2, C_YEL);
        fill_tri(B, x - 2.0f, y - s + 1.0f, x + 2.0f, y - s + 1.0f, x, y - s - 2.0f, C_ICON);
        break;
    case IC_ARROW:
        thick_line(B, x - s, y, x + s, y, 0.6f, C_ICON);
        fill_tri(B, x + s + 1.0f, y, x + s - 3.0f, y - 3.0f, x + s - 3.0f, y + 3.0f, C_ICON);
        break;
    }
}

static int wish_icon(int w)
{
    switch (w) {
    case WISH_ROLL: return IC_ROLL;
    case WISH_SNACK: return F_DOTS;
    case WISH_DARK: return IC_MOON;
    case WISH_TICKLE: return IC_WAVES;
    case WISH_ON_HEAD: return IC_HEAD;
    case WISH_FIZZ: return F_SODA;
    case WISH_WIND: return IC_SPIRAL;
    case WISH_GAME: return IC_DICE;
    case WISH_FACE: return IC_EYE;
    case WISH_HOT: return F_CHILI;
    case WISH_SHH: return IC_SHH;
    case WISH_WRONG_SIDE: return IC_FLIP;
    case WISH_STROKE: return IC_HEART;
    case WISH_FLICK: return IC_ARROW;
    default: return IC_SHH;
    }
}

/* ------------------------------------------------------------------ hats */

static void draw_hat(const band_t *B, int hat, int x, int y, float R)
{
    int s = (int)fmaxf(3, R * 0.5f);
    switch (hat) {
    case HAT_PARTY:
        fill_tri(B, x - s * 0.8f, (float)y, x + s * 0.8f, (float)y, (float)x, y - s * 1.8f, C_HAT);
        hspan(B, y - s / 2, x - s / 2, x + s / 2 + 1, C_GOLD);
        fill_circle(B, x, (int)(y - s * 1.8f), 1, C_WHITE);
        break;
    case HAT_TOP:
        rect(B, x - s * 6 / 5, y - 1, s * 12 / 5 + 1, 2, C_HAT_DK);
        rect(B, x - s * 3 / 4, y - s * 3 / 2, s * 3 / 2 + 1, s * 3 / 2, C_HAT_DK);
        rect(B, x - s * 3 / 4, y - s / 2, s * 3 / 2 + 1, 2, C_RED);
        break;
    case HAT_PROP: {
        fill_ellipse(B, x, y, s, s / 2 + 1, C_BLU);
        hspan(B, y, x - s, x + s + 1, C_RED);
        float a = G.t * 14 + G.m.wz * 0.05f;
        float c = cosf(a) * s * 1.2f;
        thick_line(B, x - c, y - s / 2.0f - 2, x + c, y - s / 2.0f - 2, 0.6f, C_GOLD);
        rect(B, x, y - s / 2 - 2, 1, 2, C_GRY);
        break;
    }
    case HAT_PANCAKE:
        fill_ellipse(B, x, y, s + 3, s / 3 + 1, C_TAN);
        hspan(B, y + s / 3 + 1, x - s - 2, x + s + 3, C_BROWN);
        rect(B, x - 1, y - s / 3 - 1, 3, 2, C_LEMON);
        break;
    case HAT_BOW:
        fill_tri(B, (float)x, (float)y, x - s * 1.0f, y - s * 0.6f, x - s * 1.0f, y + s * 0.4f, C_HEART);
        fill_tri(B, (float)x, (float)y, x + s * 1.0f, y - s * 0.6f, x + s * 1.0f, y + s * 0.4f, C_HEART);
        fill_circle(B, x, y, 1, C_HEART_DK);
        break;
    case HAT_HORNS:
        fill_tri(B, x - s * 0.9f, y + 1.0f, x - s * 0.3f, y + 1.0f, x - s * 0.8f, y - s * 1.1f, C_LIME_SH);
        fill_tri(B, x + s * 0.9f, y + 1.0f, x + s * 0.3f, y + 1.0f, x + s * 0.8f, y - s * 1.1f, C_LIME_SH);
        break;
    case HAT_FUZZ:
        for (int i = -2; i <= 2; i++) fill_circle(B, x + i * s / 3, y - 1 - (i & 1), s / 3, C_DUST);
        break;
    case HAT_CROWN:
        rect(B, x - s, y - s / 2, 2 * s + 1, s / 2 + 1, C_GOLD);
        for (int i = -1; i <= 1; i++) fill_tri(B, x + i * s - s / 2.0f, y - s / 2.0f, x + i * s + s / 2.0f,
                                               y - s / 2.0f, (float)(x + i * s), y - s * 1.2f, C_GOLD);
        break;
    }
}

/* ------------------------------------------------------------------ Chomp */

typedef struct { float w, up, down; } mouth_t;
static const mouth_t MOUTH_BASE = {12.0f, 0, 0};
static const mouth_t MOUTH_JAW = {13.7f, 1.6f, 6.8f};
static const mouth_t MOUTH_AA = {14.0f, 2.3f, 6.1f};
static const mouth_t MOUTH_OH = {4.0f, 8.6f, 8.6f};
static const mouth_t MOUTH_EE = {15.0f, 1.3f, 2.3f};
static const mouth_t MOUTH_SMALL_O = {3.0f, 2.0f, 2.0f};
static const mouth_t MOUTH_HUGE_S = {24.0f, 8.0f, 18.0f};
static const mouth_t MOUTH_PUCK = {2.0f, 1.6f, 1.6f};

static mouth_t mix(mouth_t a, mouth_t b, float k)
{
    return (mouth_t){a.w + (b.w - a.w) * k, a.up + (b.up - a.up) * k, a.down + (b.down - a.down) * k};
}

static void draw_mouth_shape(const band_t *B, float mx, float my, mouth_t m, float k, float smile)
{
    float w = m.w * k, up = m.up * k, down = m.down * k;
    if (up + down < 1.2f) {
        float sm = smile * k;
        if (w < 1.5f) { hspan(B, (int)lroundf(my), (int)lroundf(mx - 1), (int)lroundf(mx + 1), C_EYE); return; }
        for (int i = 0; i < 8; i++) {
            float u0 = -1.0f + i * 0.25f, u1 = u0 + 0.25f;
            thick_line(B, mx + u0 * w, my + sm * (0.5f - u0 * u0), mx + u1 * w, my + sm * (0.5f - u1 * u1),
                       k < 0.6f ? 0.5f : 0.75f, C_EYE);
        }
        return;
    }
    int ya = gfx_maxi(B->y0, (int)floorf(my - up - 1.5f)), yb = gfx_mini(B->y1, (int)ceilf(my + down + 1.5f) + 1);
    for (int y = ya; y < yb; y++) {
        float dy = y - my;
        float rr = (dy < 0 ? up : down) + 1.0f, q = 1.0f - dy * dy / ((rr + 0.5f) * (rr + 0.5f));
        if (q <= 0) continue;
        float hw = (w + 1.0f) * sqrtf(q);
        hspan(B, y, (int)lroundf(mx - hw), (int)lroundf(mx + hw) + 1, C_RIM);
        float ri = dy < 0 ? up : down;
        q = 1.0f - dy * dy / ((ri + 0.5f) * (ri + 0.5f));
        if (ri < 0.3f || q <= 0) continue;
        hw = (w + 0.3f) * sqrtf(q);
        hspan(B, y, (int)lroundf(mx - hw), (int)lroundf(mx + hw) + 1, C_EYE);
    }
}

static int s_syllable;
static bool s_loud;
static mouth_t s_mouth = {12.0f, 0, 0};
static float s_smile;

static void mouth_update(float dt)
{
    chomp_t *c = &G.c;
    float lvl = plat_mouth(), bright = plat_viseme();
    mouth_t tgt = MOUTH_BASE;
    float smile = c->mood == MOOD_HAPPY || c->mood == MOOD_LOVE || c->mood == MOOD_LAUGH ? 3.0f :
                  c->mood == MOOD_SAD ? -2.5f : c->mood == MOOD_ANGRY ? -1.5f : 0.8f;
    switch (c->mouth) {
    case MOUTH_BITE: tgt = mix(MOUTH_BASE, MOUTH_OH, 0.7f); break;
    case MOUTH_HUGE: tgt = MOUTH_HUGE_S; break;
    case MOUTH_CLAMP: tgt = (mouth_t){6, 0, 0}; smile = -1.5f; break;
    case MOUTH_PUCKER: tgt = MOUTH_PUCK; break;
    case MOUTH_O: tgt = MOUTH_OH; break;
    case MOUTH_GRIN: tgt = (mouth_t){14, 0, 0}; smile = 5; break;
    case MOUTH_CHEW: tgt = mix(MOUTH_BASE, MOUTH_JAW, 0.5f - 0.5f * cosf(G.t * 2 * PI_F * 4)); break;
    case MOUTH_WIDE: tgt = mix(MOUTH_BASE, MOUTH_HUGE_S, 0.8f); break;
    default:
        if (lvl > 0.02f) {
            bool now_loud = lvl > 0.35f;
            if (now_loud && !s_loud) s_syllable++;
            s_loud = now_loud;
            float open = gfx_clampf((lvl - 0.05f) * 1.7f, 0, 1);
            mouth_t shape = bright > 0.5f ? MOUTH_EE : (s_syllable % 3 == 2 ? MOUTH_OH : MOUTH_AA);
            tgt = mix(MOUTH_BASE, shape, open);
            smile = 0;
        } else if (G.listening) {
            tgt = mix(MOUTH_BASE, MOUTH_SMALL_O, 0.8f);
        } else if (c->pucker > 0) {
            tgt = MOUTH_PUCK;
        } else if (c->laugh > 0) {
            tgt = mix(MOUTH_BASE, MOUTH_JAW, 0.6f + 0.3f * sinf(G.t * 25));
        } else if (c->mood == MOOD_SCARED || c->mood == MOOD_BULGE) {
            tgt = mix(MOUTH_BASE, MOUTH_OH, 0.7f);
        } else if (c->yawn > 0) {
            tgt = mix(MOUTH_BASE, MOUTH_OH, sinf(gfx_clampf(c->yawn / 1.6f, 0, 1) * PI_F));
        } else if (c->dizzy > 0.3f) {
            tgt = mix(MOUTH_BASE, MOUTH_JAW, 0.35f + 0.15f * sinf(G.t * 7));
            smile = 0;
        } else if (G.pr == PR_ASLEEP) {
            tgt = (mouth_t){6, 0, 0};
            smile = 0.5f;
        } else if (G.cable && !c->hidden && G.game == GAME_NONE && G.pr != PR_EGG) {
            /* Puckered around his USB charging straw, pulsing gently as he drinks! */
            float sip = (G.sip_t > 0.0f) ? (0.5f + 0.5f * sinf(G.t * 18.0f)) : 0.15f;
            tgt = (mouth_t){2.0f + 1.0f * sip, 1.5f + 0.8f * sip, 1.5f + 0.8f * sip};
            smile = 0.0f;
        }
        break;
    }
    float km = 1 - powf(0.5f, dt / 0.03f);
    s_mouth = mix(s_mouth, tgt, km);
    s_smile += (smile - s_smile) * (1 - powf(0.5f, dt / 0.08f));
}

/* One eye at (ex, ey): side -1 left, +1 right; k = size scale. */
static void draw_eye(const band_t *B, int ex, int ey, int side, float k, bool dark)
{
    chomp_t *c = &G.c;
    mood_t e = c->mood;
    uint8_t body = body_colour();
    int rx = gfx_maxi(1, (int)lroundf(5 * k)), ry = gfx_maxi(2, (int)lroundf(8 * k));
    int gx = (int)lroundf(c->gaze_x * 2 * k), gy = (int)lroundf(c->gaze_y * 2 * k);
    if (dark) {   /* the big light is off: only his eyes show */
        if (G.timeout_until > G.t || e == MOOD_ANGRY) {
            thick_line(B, ex - rx - 1, ey - side * 1 - 1, ex + rx + 1, ey + side * 1 - 1, 0.6f, C_DIM);
            fill_ellipse(B, ex + gx, ey + 1, rx - 1 > 0 ? rx - 1 : 1, ry / 3, C_WHITE);
        } else if (e == MOOD_SLEEPY || G.pr == PR_ASLEEP) {
            hspan(B, ey + 1, ex - rx, ex + rx + 1, C_DIM);
        } else {
            fill_ellipse(B, ex + gx, ey + gy, rx, ry, C_DIM);
            fill_ellipse(B, ex + gx, ey + gy, gfx_maxi(0, rx - 1), gfx_maxi(1, ry - 2), C_BG);
            fill_circle(B, ex + gx * 2, ey + gy * 2, gfx_maxi(1, rx / 2), C_WHITE);
        }
        return;
    }
    if (e == MOOD_SLEEPY || e == MOOD_SHUT || G.pr == PR_ASLEEP || c->clamp > 0) {
        thick_line(B, ex - rx, ey, ex, ey + (e == MOOD_SHUT || c->clamp > 0 ? -1 : 2) * k, k < 0.6f ? 0.5f : 0.9f, C_EYE);
        thick_line(B, ex, ey + (e == MOOD_SHUT || c->clamp > 0 ? -1 : 2) * k, ex + rx, ey, k < 0.6f ? 0.5f : 0.9f, C_EYE);
        return;
    }
    if (c->dizzy > 0.3f || e == MOOD_BULGE || e == MOOD_SCARED) {   /* whites with pupils */
        int wrx = rx + 1 + (e == MOOD_BULGE), wry = ry + (e == MOOD_BULGE);
        fill_ellipse(B, ex, ey, wrx, wry, C_WHITE);
        int pr = gfx_maxi(1, (int)lroundf(2 * k));
        if (c->dizzy > 0.3f) {
            float a = G.t * 13 * side;
            fill_circle(B, ex + (int)lroundf(cosf(a) * (wrx - pr - 1)), ey + (int)lroundf(sinf(a) * (wry - pr - 1)), pr, C_EYE);
        } else {
            fill_circle(B, ex + gx, ey + gy, pr, C_EYE);
        }
        return;
    }
    float open = G.listening ? fmaxf(c->eye_open, 0.1f) : c->eye_open;
    if (e == MOOD_LOOKUP) gy = -(int)lroundf(3 * k);
    int ryb = (int)lroundf(ry * open);
    if (ryb <= 1) {
        hspan(B, ey, ex - rx, ex + rx + 1, C_EYE);
        return;
    }
    fill_ellipse(B, ex + gx, ey + gy, rx, ryb, C_EYE);
    if (e == MOOD_HAPPY || e == MOOD_LOVE || e == MOOD_LAUGH) {   /* smiling eyes */
        fill_ellipse(B, ex + gx, ey + gy + ryb / 2 + gfx_maxi(1, (int)(3 * k)), rx + 2, ryb - 1, body);
        return;
    }
    if (e == MOOD_SAD)
        thick_line(B, ex - side * (rx + 2), ey - 2 * k, ex + side * (rx - 1), ey - ryb - 3 * k, 2.2f * k + 0.3f, body);
    if (e == MOOD_ANGRY)
        thick_line(B, ex + side * (rx + 2), ey - ryb - 1, ex - side * (rx + 1), ey - ryb + 3 * k, 2.0f * k + 0.4f, body);
    if (ryb >= 4) {
        hspan(B, ey + gy - ryb / 2 - 1, ex + gx - 2, ex + gx, C_WHITE);
        hspan(B, ey + gy - ryb / 2, ex + gx - 2, ex + gx, C_WHITE);
    } else if (ryb >= 2) {
        hspan(B, ey + gy - 1, ex + gx - 1, ex + gx, C_WHITE);
    }
}

static void rot(float th, float ox, float oy, float *x, float *y)
{
    float c = cosf(th), s = sinf(th);
    *x = ox * c - oy * s;
    *y = ox * s + oy * c;
}

static void draw_egg(const band_t *B)
{
    int cx = LC + (int)lroundf(G.c.x + (G.egg_wobble > 0 ? sinf(G.t * 42) * 2.5f : 0)), cy = LC + (int)lroundf(G.c.y);
    float pulse = 0.5f + 0.5f * sinf(G.t * 3.5f);
    int rx = 14 + (pulse > 0.78f ? 1 : 0), ry = 18;
    fill_ellipse(B, cx, cy, rx, ry, C_EGG);
    fill_ellipse(B, cx - 4, cy - 6, 3, 5, C_WHITE);
    fill_circle(B, cx - 5, cy - 2, 2, C_EGG_SP);
    fill_circle(B, cx + 6, cy + 3, 3, C_EGG_SP);
    fill_circle(B, cx - 3, cy + 9, 2, C_EGG_SP);
    if (G.hatch_hits >= 1) {
        thick_line(B, cx - 10, cy - 2, cx - 3, cy + 2, 0.7f, C_BROWN_DK);
        thick_line(B, cx - 3, cy + 2, cx + 2, cy - 3, 0.7f, C_BROWN_DK);
    }
    if (G.hatch_hits >= 2) {
        thick_line(B, cx + 2, cy - 3, cx + 7, cy + 2, 0.7f, C_BROWN_DK);
        thick_line(B, cx + 7, cy + 2, cx + 11, cy - 2, 0.7f, C_BROWN_DK);
    }
}

/* Draw unmistakable stage & Adult-form features BEHIND Chomp's body (cape, wings, bunny ears, hair tufts, cane, feet) */
static void draw_form_back(const band_t *B, int cx, int cy, float rx, float ry, uint8_t col)
{
    stage_t st = (stage_t)G.s.stage;
    form_t fm = (st >= STAGE_GROWN) ? (form_t)G.s.form : FORM_NONE;
    float spd = (st >= STAGE_ANCIENT) ? 2.6f : (st >= STAGE_ELDER) ? 4.2f : (st == STAGE_KID) ? 9.5f : 7.0f;
    float bob = sinf(G.t * spd);

    /* STAR CHAMP: Fluttering red superhero cape behind body */
    if (fm == FORM_WOBBLER) {
        float fl = sinf(G.t * (st >= STAGE_ELDER ? 5.0f : 10.0f)) * 2.5f;
        fill_tri(B, cx - rx * 0.75f, cy - ry * 0.2f, cx + rx * 0.75f, cy - ry * 0.2f,
                 cx - rx * 1.35f + fl, cy + ry * 1.05f, C_RED);
        fill_tri(B, cx - rx * 0.75f, cy - ry * 0.2f, cx + rx * 0.75f, cy - ry * 0.2f,
                 cx + rx * 1.35f + fl, cy + ry * 1.05f, C_RED_SH);
    }

    /* SWEETIE: Tall fluffy pink bunny ears + fluttering white angel wings! */
    if (fm == FORM_SOFTIE) {
        int wf = (int)lroundf(sinf(G.t * (st >= STAGE_ELDER ? 4.5f : 8.0f)) * 2.5f);
        /* Left & right angel wings */
        fill_ellipse(B, cx - (int)(rx + 5), cy - 2 + wf, 6, 4, C_WHITE);
        fill_ellipse(B, cx - (int)(rx + 4), cy + 3 + wf, 4, 3, C_CREAM);
        fill_ellipse(B, cx + (int)(rx + 5), cy - 2 + wf, 6, 4, C_WHITE);
        fill_ellipse(B, cx + (int)(rx + 4), cy + 3 + wf, 4, 3, C_CREAM);
        /* Tall fluffy bunny ears rising high above head (silver-tipped in old age!) */
        uint8_t ecol = (st >= STAGE_ANCIENT) ? C_CREAM : C_PNK;
        fill_ellipse(B, cx - (int)(rx * 0.48f), cy - (int)(ry + 8), 4, 10, ecol);
        fill_ellipse(B, cx - (int)(rx * 0.48f), cy - (int)(ry + 7), 2, 7, C_WHITE);
        fill_ellipse(B, cx + (int)(rx * 0.48f), cy - (int)(ry + 8), 4, 10, ecol);
        fill_ellipse(B, cx + (int)(rx * 0.48f), cy - (int)(ry + 7), 2, 7, C_WHITE);
    }

    /* SENIOR & ANCIENT: Fluffy silver-white side hair tufts poking out by the temples! */
    if (st >= STAGE_ELDER) {
        int tr = (st >= STAGE_ANCIENT) ? 5 : 4;
        uint8_t hcol = (st >= STAGE_ANCIENT) ? C_WHITE : C_GRY;
        fill_circle(B, cx - (int)(rx * 0.92f), cy - (int)(ry * 0.42f), tr, hcol);
        fill_circle(B, cx + (int)(rx * 0.92f), cy - (int)(ry * 0.42f), tr, hcol);
        if (st >= STAGE_ANCIENT) {
            fill_circle(B, cx - (int)(rx * 0.80f), cy - (int)(ry * 0.65f), 3, C_CREAM);
            fill_circle(B, cx + (int)(rx * 0.80f), cy - (int)(ry * 0.65f), 3, C_CREAM);
        }
    }

    /* KID & TEEN: Cute round side ear-nubs */
    if (st == STAGE_KID || st == STAGE_TEEN) {
        int er = (st == STAGE_TEEN) ? 5 : 4;
        fill_circle(B, cx - (int)(rx * 0.76f), cy - (int)(ry * 0.65f), er, col);
        fill_circle(B, cx - (int)(rx * 0.76f), cy - (int)(ry * 0.65f), er - 2, C_BLUSH);
        fill_circle(B, cx + (int)(rx * 0.76f), cy - (int)(ry * 0.65f), er, col);
        fill_circle(B, cx + (int)(rx * 0.76f), cy - (int)(ry * 0.65f), er - 2, C_BLUSH);
    }

    /* TEEN, ADULTS & ELDERS: Expressive little arms + wooden spoon / walking cane! */
    if (st >= STAGE_TEEN && fm != FORM_SOFTIE) {
        int aw = (int)lroundf(bob * (G.c.dance > 0 || G.c.hop > 0 ? 3.5f : 1.2f));
        uint8_t acol = (fm == FORM_SIR) ? C_HAT_DK : (uint8_t)(col + 1);
        fill_ellipse(B, cx - (int)(rx + 3), cy + 2 - aw, 4, 3, acol);
        fill_ellipse(B, cx + (int)(rx + 3), cy + 2 + aw, 4, 3, acol);
        /* CHEF CHONK (adult): wooden spoon; SENIOR/ANCIENT (any form!): grandpa walking cane! */
        if (st >= STAGE_ELDER || fm == FORM_SIR) {
            int sx = cx + (int)(rx + 6), sy = cy + 2;
            thick_line(B, (float)sx, (float)(sy - 4), (float)sx, (float)(sy + 14), 0.9f, C_BROWN);
            fill_circle(B, sx + 2, sy - 4, 2, (st >= STAGE_ANCIENT) ? C_GOLD : C_TAN);
            hspan(B, sy - 5, sx, sx + 4, (st >= STAGE_ANCIENT) ? C_GOLD : C_TAN);
        } else if (fm == FORM_CHONK) {
            int sx = cx + (int)(rx + 6), sy = cy - 4 + aw;
            thick_line(B, (float)sx, (float)(sy + 7), (float)(sx + 2), (float)(sy - 6), 0.9f, C_BROWN);
            fill_ellipse(B, sx + 2, sy - 7, 3, 4, C_TAN);
        }
    } else if (st >= STAGE_ELDER && fm == FORM_SOFTIE) {
        /* Even Grandma Sweetie gets a dainty golden walking cane! */
        int sx = cx + (int)(rx + 6), sy = cy + 3;
        thick_line(B, (float)sx, (float)(sy - 3), (float)sx, (float)(sy + 13), 0.8f, C_BROWN);
        fill_circle(B, sx + 2, sy - 3, 2, C_GOLD);
    }

    /* KID..ANCIENT: Cute feet / cozy grandpa slippers peeking out underneath! */
    if (st >= STAGE_KID) {
        int lk = (int)lroundf(bob * (st >= STAGE_ANCIENT ? 0.8f : 1.5f));
        uint8_t fcol = (st >= STAGE_ELDER) ? C_BROWN
                     : (fm == FORM_WOBBLER) ? C_RED
                     : (fm == FORM_SIR) ? C_HAT_DK : (uint8_t)(col + 1);
        int fx = (int)(rx * 0.45f), fy = (int)(ry + 2);
        fill_ellipse(B, cx - fx, cy + fy + lk, 5, 3, fcol);
        fill_ellipse(B, cx + fx, cy + fy - lk, 5, 3, fcol);
        if (st >= STAGE_ELDER) {   /* fuzzy cream grandpa slipper trim */
            hspan(B, cy + fy - 1 + lk, cx - fx - 3, cx - fx + 3, C_CREAM);
            hspan(B, cy + fy - 1 - lk, cx + fx - 3, cx + fx + 3, C_CREAM);
        } else if (fm == FORM_WOBBLER) {   /* white sneaker stripes */
            hspan(B, cy + fy + lk, cx - fx - 3, cx - fx + 3, C_WHITE);
            hspan(B, cy + fy - lk, cx + fx - 3, cx + fx + 3, C_WHITE);
        }
    }
}

/* Draw body clothing/patches (UNDER eyes & mouth so face stays crisp) */
static void draw_form_body_detail(const band_t *B, int cx, int cy, float rx, float ry)
{
    if (G.s.stage < STAGE_GROWN) return;
    form_t fm = (form_t)G.s.form;
    if (fm == FORM_CHONK) {
        fill_ellipse(B, cx, cy + (int)(ry * 0.54f), (int)(rx * 0.56f), (int)(ry * 0.34f), C_WHITE);
        fill_circle(B, cx - 4, cy + (int)(ry * 0.48f), 1, C_GOLD);
        fill_circle(B, cx + 4, cy + (int)(ry * 0.48f), 1, C_GOLD);
    } else if (fm == FORM_WOBBLER) {
        int sy = cy + (int)(ry * 0.56f);
        hspan(B, sy, cx - 4, cx + 5, C_GOLD);
        rect(B, cx - 1, sy - 3, 3, 7, C_GOLD);
    } else if (fm == FORM_SOFTIE) {
        fill_ellipse(B, cx, cy + (int)(ry * 0.52f), (int)(rx * 0.45f), (int)(ry * 0.28f), C_CREAM);
    } else if (fm == FORM_SIR) {
        int ty = cy + (int)(ry * 0.42f);
        fill_tri(B, (float)(cx - 7), (float)ty, (float)(cx + 7), (float)ty, (float)cx, (float)(ty + 11), C_WHITE);
        fill_tri(B, (float)cx, (float)(ty + 1), (float)(cx - 6), (float)(ty - 2), (float)(cx - 6), (float)(ty + 4), C_RED);
        fill_tri(B, (float)cx, (float)(ty + 1), (float)(cx + 6), (float)(ty - 2), (float)(cx + 6), (float)(ty + 4), C_RED);
        fill_circle(B, cx, ty + 1, 1, C_GOLD);
    }
}

/* Draw unmistakable stage & Adult-form features OVER eyes/mouth (hats, monocle, visor, mustache, orbiting stars) */
static void draw_form_front(const band_t *B, int cx, int cy, float rx, float ry, float R, float k)
{
    stage_t st = (stage_t)G.s.stage;
    form_t fm = (st >= STAGE_GROWN) ? (form_t)G.s.form : FORM_NONE;
    int top_y = cy - (int)(ry * 0.92f);

    /* BABY: Cute curly baby sprout/tuft on top of head */
    if (st == STAGE_CHOMPLET) {
        thick_line(B, (float)cx, (float)top_y, (float)(cx - 2), (float)(top_y - 5), 0.8f, C_YEL);
        fill_circle(B, cx + 1, top_y - 5, 2, C_GOLD);
        return;
    }

    /* TEEN: Colored preview crest showing which Adult evolution is currently leading! */
    if (st == STAGE_TEEN) {
        int lead = evo_leading_path();
        uint8_t cc = lead == EVO_FEED ? C_ORANGE : lead == EVO_PLAY ? C_CYAN : lead == EVO_TALK ? C_HEART : C_GOLD;
        fill_tri(B, cx - 5.0f, (float)(top_y + 1), cx + 5.0f, (float)(top_y + 1), (float)cx, (float)(top_y - 7), cc);
        fill_circle(B, cx, top_y - 7, 1, C_WHITE);
        return;
    }

    if (st < STAGE_GROWN) return;

    /* 1. CHEF CHONK (FEED Path): Tall Puffy White Chef Toque + Mustache (turns silver in old age!) */
    if (fm == FORM_CHONK) {
        int my = cy + (int)(2 * k);
        uint8_t mcol = (st >= STAGE_ELDER) ? C_WHITE : C_BROWN;
        uint8_t mtip = (st >= STAGE_ELDER) ? C_GRY : C_BROWN_DK;
        fill_ellipse(B, cx - 5, my, 5, 2, mcol);
        fill_ellipse(B, cx + 5, my, 5, 2, mcol);
        fill_circle(B, cx - 10, my - 1, 1, mtip);
        fill_circle(B, cx + 10, my - 1, 1, mtip);
        rect(B, cx - 11, top_y - 5, 23, 6, C_WHITE);
        hspan(B, top_y, cx - 11, cx + 12, C_GRY);
        fill_circle(B, cx - 7, top_y - 9, 6, C_WHITE);
        fill_circle(B, cx,     top_y - 12, 7, C_WHITE);
        fill_circle(B, cx + 7, top_y - 9, 6, C_WHITE);
    } else if (fm == FORM_WOBBLER) {
        /* 2. STAR CHAMP (PLAY Path): Star Visor (replaces with reading glasses in old age!) + Propeller Cap */
        if (st < STAGE_ELDER) {
            int vy = cy - (int)(19 * k);
            rect(B, cx - (int)(rx * 0.72f), vy - 2, (int)(rx * 1.44f), 4, C_GOLD);
            rect(B, cx - (int)(rx * 0.55f), vy - 1, (int)(rx * 1.10f), 2, C_CYAN);
        }
        draw_hat(B, HAT_PROP, cx, top_y, R * 1.08f);
        for (int i = 0; i < 2; i++) {
            float a = G.t * (st >= STAGE_ELDER ? 1.5f : 3.0f) + i * PI_F;
            int sx = cx + (int)lroundf(cosf(a) * (rx + 9));
            int oy = cy + (int)lroundf(sinf(a) * (ry * 0.55f)) - 4;
            hspan(B, oy, sx - 2, sx + 3, C_GOLD);
            rect(B, sx, oy - 2, 1, 5, C_GOLD);
        }
    } else if (fm == FORM_SOFTIE) {
        /* 3. SWEETIE (TALK & LOVE Path): Big Red-Pink Ribbon Bow + Floating Heart! */
        draw_hat(B, HAT_BOW, cx, top_y - 2, R * 1.15f);
        int hy = cy - (int)(ry * 0.65f) + (int)lroundf(sinf(G.t * 4.0f) * 3.0f);
        blit8(B, cx + (int)(rx + 4), hy, HEART, 7, 6, C_HEART);
    } else if (fm == FORM_SIR) {
        /* 4. SIR CHOMPS (CARE Path): Gold Monocle & Chain + Mustache + Tall Victorian Top Hat! */
        int my = cy + (int)(2 * k);
        uint8_t mcol = (st >= STAGE_ELDER) ? C_WHITE : C_BROWN_DK;
        fill_ellipse(B, cx - 5, my, 5, 2, mcol);
        fill_ellipse(B, cx + 5, my, 5, 2, mcol);
        int ex2 = cx + (int)lroundf(13 * k), ey2 = cy - (int)lroundf(14 * k);
        ring_circle(B, ex2, ey2, gfx_maxi(5, (int)lroundf(8 * k)), C_GOLD);
        thick_line(B, (float)(ex2 + (int)(7 * k)), (float)(ey2 + 3), (float)(ex2 + (int)(8 * k)), (float)(ey2 + 16), 0.5f, C_GOLD);
        draw_hat(B, HAT_TOP, cx, top_y, R * 1.15f);
    }

    /* SENIOR (Stage 5) & ANCIENT (Stage 6): Bushy white eyebrows, spectacles & flowing white beard! */
    if (st >= STAGE_ELDER) {
        int ex1 = cx - (int)lroundf(13 * k), ex2 = cx + (int)lroundf(13 * k);
        int ey  = cy - (int)lroundf(14 * k);
        /* Round grandpa reading glasses (unless Sir Chomps already has his monocle on right eye) */
        int gr = gfx_maxi(4, (int)lroundf(7.5f * k));
        if (fm != FORM_SIR) {
            ring_circle(B, ex1, ey, gr, C_ICE);
            ring_circle(B, ex2, ey, gr, C_ICE);
            hspan(B, ey, ex1 + gr, ex2 - gr + 1, C_ICE);
        }
        /* Bushy silver-white eyebrows overhanging the eyes! */
        int by = ey - gr - 1;
        if (st >= STAGE_ANCIENT) {
            fill_ellipse(B, ex1, by, 6, 2, C_WHITE);
            fill_ellipse(B, ex2, by, 6, 2, C_WHITE);
        } else {
            thick_line(B, (float)(ex1 - 4), (float)(by + 1), (float)(ex1 + 4), (float)(by - 1), 0.9f, C_WHITE);
            thick_line(B, (float)(ex2 - 4), (float)(by - 1), (float)(ex2 + 4), (float)(by + 1), 0.9f, C_WHITE);
        }
        /* Facial hair: trimmed grandpa goatee for Senior; HUGE flowing wizard beard for Ancient (pearls for Grandma Sweetie!) */
        if (st == STAGE_ELDER && fm != FORM_SOFTIE) {
            int gy = cy + (int)(ry * 0.72f);
            fill_ellipse(B, cx, gy, 5, 4, C_WHITE);
            fill_ellipse(B, cx, gy + 2, 3, 2, C_CREAM);
        } else if (st >= STAGE_ANCIENT && fm == FORM_SOFTIE) {
            /* Grandma Sweetie: lovely white pearl necklace + floating senile '?'! */
            for (int i = -2; i <= 2; i++) {
                int px = cx + i * 4;
                int py = cy + (int)(ry * 0.66f) + (i * i) / 2;
                fill_circle(B, px, py, 2, C_CREAM);
                rect(B, px, py - 1, 1, 1, C_WHITE);
            }
            if (G.c.mood == MOOD_LOOKUP || (((int)(G.t * 0.5f)) % 4 == 0)) {
                int qy = top_y - 11 + (int)lroundf(sinf(G.t * 3.0f) * 2.0f);
                draw_text(B, "?", cx - (int)(rx * 0.95f) - 4, qy, C_GOLD);
            }
        } else if (st >= STAGE_ANCIENT) {
            int sw = (int)lroundf(sinf(G.t * 2.2f) * 1.2f);
            int by0 = cy + (int)(ry * 0.42f);
            fill_tri(B, (float)(cx - 10), (float)by0, (float)(cx + 10), (float)by0,
                     (float)(cx + sw), (float)(cy + (int)(ry * 1.18f)), C_WHITE);
            fill_circle(B, cx - 6, by0 + 2, 4, C_WHITE);
            fill_circle(B, cx + 6, by0 + 2, 4, C_WHITE);
            fill_circle(B, cx,     by0 + 4, 5, C_WHITE);
            fill_circle(B, cx + sw, cy + (int)(ry * 0.95f), 4, C_CREAM);
            /* Cute senile floating '?' thought mark when Ancient Chomp is pondering/forgetting! */
            if (G.c.mood == MOOD_LOOKUP || (((int)(G.t * 0.5f)) % 4 == 0)) {
                int qy = top_y - 11 + (int)lroundf(sinf(G.t * 3.0f) * 2.0f);
                draw_text(B, "?", cx - (int)(rx * 0.95f) - 4, qy, C_GOLD);
            }
        }
    }
}

/* Draw striped bendy drinking straw from the bottom USB-C port cleanly around the dock into Chomp's mouth! */
static void draw_straw_seg(const band_t *B, float ax, float ay, float bx, float by, float dist_off, float sip_spd)
{
    float len = hypotf(bx - ax, by - ay);
    if (len < 0.5f) return;
    float dx = (bx - ax) / len, dy = (by - ay) / len;
    thick_line(B, ax, ay, bx, by, 1.05f, C_WHITE);
    /* Classic red-and-white diagonal straw stripes */
    for (float d = fmodf(5.0f - fmodf(dist_off, 5.0f), 5.0f); d < len; d += 5.0f) {
        float d1 = fminf(len, d + 2.0f);
        thick_line(B, ax + dx * d, ay + dy * d, ax + dx * d1, ay + dy * d1, 1.05f, C_RED);
    }
    /* Animated glowing juice/charge droplets racing UP the straw into Chomp's mouth! */
    float phase = fmodf(G.t * sip_spd, 16.0f);
    for (float d = fmodf(phase - fmodf(dist_off, 16.0f) + 32.0f, 16.0f); d < len; d += 16.0f) {
        int px = (int)lroundf(ax + dx * d);
        int py = (int)lroundf(ay + dy * d);
        fill_circle(B, px, py, 1, (G.sip_t > 0.0f) ? C_CYAN : C_LEMON);
        hspan(B, py, px, px + 1, C_WHITE);
    }
}

static void draw_charging_straw(const band_t *B, float qx, float qy)
{
    /* Route cleanly from 6 o'clock USB-C port around the bottom dock gap into Chomp's mouth! */
    float side = (G.c.x < -10.0f) ? -1.0f : 1.0f;
    float x0 = (float)LC, y0 = (float)(LC + JAR_R);
    float x0b = (float)LC + side * 13.0f, y0b = 145.0f;
    float x1 = (float)LC + side * 16.5f, y1 = 132.0f;
    float x2 = qx + side * 10.0f, y2 = qy + 7.0f;
    if (y2 > 120.0f) y2 = 120.0f;
    float spd = (G.sip_t > 0.0f) ? 44.0f : 15.0f;

    float l0 = hypotf(x0b - x0, y0b - y0);
    float l1 = hypotf(x1 - x0b, y1 - y0b);
    float l2 = hypotf(x2 - x1, y2 - y1);
    draw_straw_seg(B, x0, y0, x0b, y0b, 0.0f, spd);
    draw_straw_seg(B, x0b, y0b, x1, y1, l0, spd);
    draw_straw_seg(B, x1, y1, x2, y2, l0 + l1, spd);
    draw_straw_seg(B, x2, y2, qx, qy, l0 + l1 + l2, spd);

    /* Cute ribbed bendy-straw accordion joint at elbow (x2, y2) */
    fill_circle(B, (int)lroundf(x2), (int)lroundf(y2), 1, C_WHITE);
    hspan(B, (int)lroundf(y2), (int)lroundf(x2) - 1, (int)lroundf(x2) + 2, C_RED);

    /* Slim glowing USB-C plug tip right at the 6 o'clock charging socket */
    rect(B, LC - 2, LC + JAR_R - 1, 5, 2, C_GRY);
    hspan(B, LC + JAR_R - 1, LC - 1, LC + 2, (G.sip_t > 0.0f || (((int)(G.t * 2)) & 1)) ? C_CYAN : C_GOLD);
}

static void draw_chomp(const band_t *B, bool dark)
{
    chomp_t *c = &G.c;
    if (c->invisible > 0.5f) return;
    float R = c->R * (1 + 0.25f * c->swell);
    float jx = 0, jy = 0;
    if (c->shiver > 0) {
        jx = ((int)(G.t * 47) % 3 - 1) * c->shiver;
        jy = ((int)(G.t * 53) % 3 - 1) * c->shiver;
    }
    float ux = sinf(c->th), uy = -cosf(c->th);
    float hop = 0;
    if (c->hop > 0) hop = sinf((0.35f - c->hop) / 0.35f * PI_F) * R * 0.25f;
    float bx = c->x + jx + ux * hop, by = c->y + jy + uy * hop;
    /* squash / stretch, axis-aligned */
    float sq = c->sq, ax = c->sq_nx, ay = c->sq_ny;
    if (c->splat > 0) { sq = 0.4f; ax = c->splat_nx; ay = c->splat_ny; }
    if (c->stretch > 0) {
        sq = -c->stretch;
        float d = hypotf(c->stretch_x, c->stretch_y) + 0.01f;
        ax = c->stretch_x / d;
        ay = c->stretch_y / d;
        bx += ax * R * c->stretch * 0.6f;
        by += ay * R * c->stretch * 0.6f;
    }
    if (c->bow > 0) { sq = 0.35f; ax = -ux; ay = -uy; }
    if (c->melt > 0) {
        sq = 0.5f * gfx_clampf(fminf((4.5f - c->melt) * 3, c->melt * 2), 0, 1);
        ax = -ux;
        ay = -uy;
    }
    if (c->freeze > 0) sq *= 0.3f;
    float rx = R, ry = R;
    /* Distinct Adult body silhouettes! */
    if (G.s.stage >= STAGE_GROWN) {
        if (G.s.form == FORM_CHONK) { rx = R * 1.15f; ry = R * 0.94f; }
        else if (G.s.form == FORM_SIR) { rx = R * 0.92f; ry = R * 1.10f; }
    }
    if (fabsf(ax) > fabsf(ay)) { rx *= (1 - sq); ry *= (1 + sq * 0.6f); }
    else { ry *= (1 - sq); rx *= (1 + sq * 0.6f); }
    if (sq > 0) { bx += ax * R * sq * 0.6f; by += ay * R * sq * 0.6f; }
    int cx = LC + (int)lroundf(bx), cy = LC + (int)lroundf(by);
    float k = R / 36.0f;
    if (G.s.stage == STAGE_CHOMPLET) k *= 1.15f;   /* cute oversized baby eyes! */
    uint8_t col = body_colour();

    if (dark) {
        float ex, ey;
        rot(c->th, -13 * k, -14 * k, &ex, &ey);
        draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), -1, k, true);
        rot(c->th, 13 * k, -14 * k, &ex, &ey);
        draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), 1, k, true);
        return;
    }

    /* Evolution sparkle halo during ceremony */
    if (G.evo_flash_t > 0 && (((int)(G.t * 14)) & 1)) {
        ring_circle(B, cx, cy, (int)(fmaxf(rx, ry) + 5), C_GOLD);
    }

    draw_form_back(B, cx, cy, rx, ry, col);
    draw_ball(B, cx, cy, (int)lroundf(rx), (int)lroundf(ry), (uint8_t)col);

    if (G.s.dust) {
        for (int i = 0; i < 9; i++) {
            float a = i * 2.4f;
            int px = cx + (int)lroundf(cosf(a) * R * (0.3f + 0.07f * i)), py = cy + (int)lroundf(sinf(a) * R * (0.3f + 0.06f * i));
            fill_circle(B, px, py, 0, C_DUST);
        }
    }
    /* Body clothing details (apron/tuxedo/belly) under face */
    draw_form_body_detail(B, cx, cy, rx, ry);

    /* the face */
    if (c->face == FACE_BOTTOM) {
        float x0, y0, x1, y1;
        rot(c->th, 0, R * 0.15f, &x0, &y0);
        rot(c->th, 0, R * 0.95f, &x1, &y1);
        thick_line(B, cx + x0, cy + y0, cx + x1, cy + y1, fmaxf(0.5f, k * 1.2f), (uint8_t)(col + 1));
    } else if (c->face == FACE_NORMAL) {
        float ex, ey, ex2, ey2, mx, my;
        rot(c->th, -13 * k, -14 * k, &ex, &ey);
        rot(c->th, 13 * k, -14 * k, &ex2, &ey2);
        rot(c->th, 0, 7 * k, &mx, &my);
        draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), -1, k, false);
        draw_eye(B, cx + (int)lroundf(ex2), cy + (int)lroundf(ey2), 1, k, false);
        if (c->mood == MOOD_HAPPY || c->mood == MOOD_LOVE || c->mood == MOOD_LAUGH ||
            G.s.stage == STAGE_CHOMPLET || (G.s.stage >= STAGE_GROWN && G.s.form == FORM_SOFTIE)) {
            float bx1, by1, bx2, by2;
            rot(c->th, -22 * k, 1, &bx1, &by1);
            rot(c->th, 22 * k, 1, &bx2, &by2);
            fill_ellipse(B, cx + (int)bx1, cy + (int)by1, gfx_maxi(1, (int)(3 * k)), gfx_maxi(1, (int)(1.5f * k)), C_BLUSH);
            fill_ellipse(B, cx + (int)bx2, cy + (int)by2, gfx_maxi(1, (int)(3 * k)), gfx_maxi(1, (int)(1.5f * k)), C_BLUSH);
        }
        if (G.cable && !c->hidden && G.game == GAME_NONE) {
            draw_charging_straw(B, cx + mx, cy + my);
        }
        draw_mouth_shape(B, cx + mx, cy + my, s_mouth, k, s_smile);
    }
    /* Hats, monocle, visor, mustache & sparkles cleanly OVER face */
    draw_form_front(B, cx, cy, rx, ry, R, k);
    if (c->fire > 0) {
        int fx = cx + (int)lroundf(ux * R * 1.05f), fy = cy + (int)lroundf(uy * R * 1.05f) - 2;
        float f = sinf(G.t * 20) * 1.5f;
        fill_ellipse(B, fx, fy, (int)(R * 0.35f), (int)(R * 0.5f + f), C_FLAME);
        fill_ellipse(B, fx, fy + 1, (int)(R * 0.18f), (int)(R * 0.28f), C_LEMON);
    }
    if (c->queasy > 0) {
        for (int i = -1; i <= 1; i++)
            for (int j = 0; j < 4; j++)
                hspan(B, cy - (int)R - 3 - j * 2, cx + i * 5 + ((j + (int)(G.t * 4)) & 1), cx + i * 5 + ((j + (int)(G.t * 4)) & 1) + 1, C_STINK);
    }
}

/* ------------------------------------------------------------------ props */

static void draw_prop(const band_t *B, const prop_t *p)
{
    int x = LC + (int)lroundf(p->x), y = LC + (int)lroundf(p->y);
    float k = G.c.R / 36.0f;
    switch (p->type) {
    case P_CRUMB: hspan(B, y, x, x + 1 + (p->sub == 2), p->sub ? C_TAN : C_DOT); break;
    case P_FOOD:
        if (p->sub == F_PANCAKE && p->a > 0) {   /* flipping in the air */
            float f = cosf(p->age * 14);
            fill_ellipse(B, x, y, 5, (int)lroundf(fabsf(f) * 2.5f), f > 0 ? C_TAN : C_BROWN);
        } else {
            draw_food(B, p->sub, x, y, p->life > 0 && p->life < 7 && p->sub == F_DOTS ? 3 : 4);
        }
        break;
    case P_HEART: blit8(B, x - 3, y - 3, HEART, 7, 6, p->age > 1.0f ? C_HEART_DK : C_HEART); break;
    case P_Z: draw_text(B, "Z", x - 2, y - 3, p->age < 0.3f ? C_ZZZ_DK : C_ZZZ); break;
    case P_SOCK:
        rect(B, x - 2, y - 5, 4, 7, C_WHITE);
        rect(B, x - 2, y + 1, 7, 3, C_WHITE);
        rect(B, x - 2, y - 3, 4, 1, C_RED);
        break;
    case P_PLOP:
        fill_ellipse(B, x, y + 1, 5, 2, C_BROWN);
        fill_ellipse(B, x, y - 1, 3, 2, C_BROWN);
        fill_circle(B, x, y - 3, 1, C_BROWN_DK);
        for (int j = 0; j < 3; j++) hspan(B, y - 6 - j * 2, x - 3 + ((j + (int)(G.t * 3)) & 1), x - 2 + ((j + (int)(G.t * 3)) & 1), C_STINK);
        for (int j = 0; j < 3; j++) hspan(B, y - 6 - j * 2, x + 3 + ((j + (int)(G.t * 3) + 1) & 1), x + 4 + ((j + (int)(G.t * 3) + 1) & 1), C_STINK);
        break;
    case P_FLY:
        hspan(B, y, x, x + 1, C_FLY);
        if ((int)(G.t * 20) & 1) hspan(B, y - 1, x - 1, x + 2, C_GRY);
        break;
    case P_EYE: {
        int rx = gfx_maxi(1, (int)lroundf(5 * k)), ry = gfx_maxi(2, (int)lroundf(8 * k));
        fill_ellipse(B, x, y, rx, ry, C_EYE);
        hspan(B, y - ry / 2, x - 1, x + 1, C_WHITE);
        break;
    }
    case P_MOUTH: {   /* keeps chomping */
        float o = 0.5f + 0.5f * sinf(p->age * 9);
        draw_mouth_shape(B, (float)x, (float)y, mix(MOUTH_BASE, MOUTH_JAW, o), fmaxf(k, 0.45f), 0);
        break;
    }
    case P_HAT: draw_hat(B, p->sub, x, y + 3, G.c.R); break;
    case P_LETTER: {
        char s[2] = {(char)p->sub, 0};
        draw_text(B, s, x - 2, y - 3, C_SAY);
        break;
    }
    case P_PUFF: {
        int r = 2 + (int)(p->age * 8);
        uint8_t c = p->age > 0.6f ? C_DIM : C_STINK;
        fill_circle(B, x, y, r / 2, c);
        fill_circle(B, x + r / 2, y - 1, r / 3, c);
        fill_circle(B, x - r / 2, y + 1, r / 3, c);
        break;
    }
    case P_STAR:
        hspan(B, y, x - 2, x + 3, C_GOLD);
        rect(B, x, y - 2, 1, 5, C_GOLD);
        break;
    case P_SHELL:
        fill_ellipse(B, x, y, 4, 3, C_EGG);
        for (int i = -1; i <= 1; i++) fill_tri(B, x + i * 3 - 1.5f, y - 2.0f, x + i * 3 + 1.5f, y - 2.0f, (float)(x + i * 3), y - 4.0f, C_EGG);
        break;
    case P_DROP: fill_circle(B, x, y, 1, C_WATER); break;
    case P_KERNEL:
        if (p->a > 0) { fill_circle(B, x, y, 2, C_CREAM); fill_circle(B, x + 1, y - 1, 1, C_WHITE); }
        else { hspan(B, y, x - 1, x + 2, C_TAN); hspan(B, y + 1, x - 1, x + 2, C_BROWN); }
        break;
    case P_SPARK: hspan(B, y, x, x + 1, ((int)(p->age * 20) & 1) ? C_WHITE : C_GOLD); break;
    case P_NOTE:
        fill_circle(B, x, y + 2, 1, C_ICON);
        rect(B, x + 1, y - 3, 1, 5, C_ICON);
        break;
    case P_BALL:
        draw_ball(B, x, y, 5, 5, C_PNK);
        hspan(B, y, x - 4, x + 5, C_WHITE);
        break;
    case P_TRINKET:
        draw_trinket(B, p->sub, x, y);
        if (((int)(G.t * 3 + p->x)) % 6 == 0) hspan(B, y - 3, x + 2, x + 3, C_WHITE);   /* a glint */
        break;
    case P_BUBBLE:
        ring_circle(B, x, y, p->sub, C_CYAN);
        hspan(B, y - p->sub / 2, x - p->sub / 2, x - p->sub / 2 + 1, C_WHITE);
        break;
    }
}

static bool prop_behind(const prop_t *p)
{
    return p->type == P_CRUMB || p->type == P_PLOP || p->type == P_SOCK || p->type == P_KERNEL || p->type == P_TRINKET ||
           p->type == P_SHELL || (p->type == P_FOOD && !(p->flags & PF_HELD));
}

__attribute__((unused)) static void draw_plant(const band_t *B)
{
    if (!G.s.plant) return;
    int x = LC + (int)(-JAR_R * 0.62f), y = LC + (int)(JAR_R * 0.62f);
    fill_ellipse(B, x, y + 2, 5, 2, C_BROWN_DK);
    if (G.s.plant == 1) { fill_circle(B, x, y, 1, C_TAN); return; }
    rect(B, x, y - 7, 1, 8, C_LEAF_DK);
    fill_ellipse(B, x - 2, y - 5, 2, 1, C_LEAF);
    fill_ellipse(B, x + 2, y - 3, 2, 1, C_LEAF);
    if (G.s.plant >= 3) fill_circle(B, x, y - 9, 3, C_ORANGE);
}

__attribute__((unused)) static void draw_kevin(const band_t *B)
{
    if (G.s.stage < STAGE_KID || G.c.hidden) return;
    float hop = (G.kevin_blame || G.kevin_hop > G.t) && fmodf(G.t, 1.0f) < 0.3f ? -2 : 0;
    int x, y;
    switch (G.kevin_mode) {
    case 1: x = LC + (int)G.c.x; y = LC + (int)(G.c.y - G.c.R - 2); break;   /* on his head */
    case 2: return;                                                           /* missing */
    case 4: x = LC + 50; y = LC - 50; break;                                  /* on the rim */
    case 5:                                                                   /* hiding: one pixel */
        x = LC + (int)G.kevin_x;
        y = LC + (int)G.kevin_y;
        hspan(B, y, x, x + 1, C_KEVIN);
        if (fmodf(G.t, 3.0f) < 0.25f) { hspan(B, y - 2, x + 2, x + 3, C_WHITE); hspan(B, y + 2, x - 2, x - 1, C_WHITE); }
        return;
    case 6:                                                                   /* in the saucer's beam */
        x = LC + (int)G.kevin_x + (int)(sinf(G.t * 9) * 1.5f);
        y = LC + (int)G.kevin_y;
        break;
    default: {
        float a = G.t * 0.15f;
        x = LC + (int)(cosf(a) * 40);
        y = LC + (int)(JAR_R * 0.75f) - (int)fabsf(sinf(a * 3)) * 2;
        break;
    }
    }
    y += (int)hop;
    hspan(B, y, x, x + 1, C_KEVIN);
    if (G.kevin_mode == 3) hspan(B, y, x + 4, x + 5, C_KEVIN);   /* two Kevins */
    if (G.kevin_hat) {   /* back from the saucer, in a hat */
        hspan(B, y - 1, x - 1, x + 2, C_HAT);
        hspan(B, y - 2, x, x + 1, C_HAT);
    }
}

/* ------------------------------------------------------------------ ring, panel, overlays */

static void draw_ring(const band_t *B)
{
    uint8_t seg[NSEG];
    memset(seg, 0, sizeof(seg));
    bool on = false;
    if (G.listening) {
        float lvl = gfx_clampf(plat_mic_level() * 1.5f, 0, 1);
        int lit = (int)lroundf(lvl * NSEG / 2);
        for (int s = 0; s < NSEG; s++) {
            int fb = s < NSEG / 2 ? NSEG / 2 - 1 - s : s - NSEG / 2;
            seg[s] = fb < lit ? C_CYAN : C_CYAN_DK;
        }
        on = true;
    } else if (G.thinking) {
        int head = (int)(G.t * 24) % NSEG;
        for (int k = 0; k < 8; k++) seg[(head - k + NSEG) % NSEG] = k < 3 ? C_GOLD : C_GOLD_DK;
        on = true;
    } else if (G.windup_segs > 0) {
        int lit = gfx_mini(NSEG, G.windup_segs * 4);
        for (int s = 0; s < lit; s++) seg[s] = s < 48 ? C_CYAN : C_CYAN_DK;
        on = true;
    } else if (G.ring_until > G.t || G.panel == PANEL_MAIN || G.panel == PANEL_BOOK || G.peek_until > G.t ||
               (G.panel == PANEL_HELP && help_page(G.help_page)->ring)) {
        /* the growth ring: naps to the next change, a gap between each */
        int need, done;
        switch (G.s.stage) {
        case STAGE_CHOMPLET: need = 1; done = 0; break;
        case STAGE_KID: need = 3; done = G.s.naps - 1; break;
        case STAGE_TEEN: need = 3; done = G.s.naps - 4; break;
        default: need = 3; done = G.s.naps_since_form > 3 ? 3 : G.s.naps_since_form; break;
        }
        int per = NSEG / need;
        for (int s = 0; s < NSEG; s++) {
            int arc = s / per, in = s % per;
            if (in >= per - 1 || arc >= need) continue;
            seg[s] = arc < done ? C_GOLD : C_GOLD_DK;
        }
        /* he ate a bit of the ring */
        if (G.ring_until > G.t && G.ask == ASK_NONE && G.ring_until - G.t < 3.1f && G.s.tummy < 60) seg[NSEG / 2] = 0;
        on = true;
        /* pips: one per need topped up since the last nap */
        for (int i = 0; i < 5; i++) {
            float a = -0.28f + i * 0.14f;
            int px = LC + (int)lroundf(sinf(a) * 66), py = LC - (int)lroundf(cosf(a) * 66);
            fill_circle(B, px, py, 1, i < G.s.pips ? C_HEART : C_HEART_DK);
        }
    }
    if (on) ring_draw(B, seg);
}

static int pict_icon(int p)
{
    switch (p) {
    case ASK_TUMMY: case ASK_SUPPER: return IC_FOODS;
    case ASK_FUN: return IC_DICE;
    case ASK_MESS: return IC_TILT;
    case ASK_ZIP: return IC_MOON;
    case 100: return IC_TILT;
    case 101: return IC_HAND;
    case 102: return IC_WAVES;
    case 103: return IC_BUTTON;
    case 104: return IC_BULB;
    case 105: return IC_SNOW;
    default: return IC_SHH;
    }
}

static void draw_pict(const band_t *B)
{
    if (G.pict_until < G.t) return;
    bool top = G.c.y > -8;
    if (G.pict >= 100) {   /* Chomp says: big verb picture */
        static const char *const W[] = {"TILT", "TAP", "JIGGLE", "BOOP", "LIGHTS", "FREEZE"};
        int y = top ? 34 : 112;
        int ic = pict_icon(G.pict);
        frame(B, LC - 14, y - 12, 28, 24, C_PANEL_HI);
        draw_icon(B, ic, LC, y, 7);
        /* the word is in the caption (what he says: "Do not tap." under a tap picture is the trap);
         * with captions elsewhere (panel open), label the picture */
        if (G.pict - 100 < 6 && s_cap_mode != 3 && s_cap_mode != 4) {
            const char *w = W[G.pict - 100];
            draw_text(B, w, LC - text_width(w) / 2, top ? y + 15 : y - 22, C_ICON);
        }
        return;
    }
    if (((int)(G.t * 2.5f)) & 1) return;   /* blinking */
    int y = top ? 20 : 134;
    bool two = G.pict == ASK_TUMMY || G.pict == ASK_SUPPER || G.pict == ASK_ZIP;
    draw_icon(B, pict_icon(G.pict), two ? LC - 7 : LC, y, 6);
    /* the input to use: a finger swiping in for food, a tilt to rock him to sleep */
    if (G.pict == ASK_TUMMY || G.pict == ASK_SUPPER) draw_icon(B, IC_HAND, LC + 9, y, 5);
    if (G.pict == ASK_ZIP) draw_icon(B, IC_TILT, LC + 9, y, 5);
}

__attribute__((unused)) static void draw_wish(const band_t *B)
{
    float fbx, fby;
    if (!wish_bubble_pos(&fbx, &fby)) return;
    chomp_t *c = &G.c;
    float side = c->x > 0 ? -1 : 1;
    int hx = LC + (int)(c->x + side * c->R * 0.7f), hy = LC + (int)(c->y - c->R * 0.9f);
    int bx = LC + (int)lroundf(fbx), by = LC + (int)lroundf(fby);
    fill_circle(B, hx + (int)(side * 3), hy - 3, 1, C_ICON);
    fill_circle(B, hx + (int)(side * 7), hy - 8, 1, C_ICON);
    fill_circle(B, bx, by, 9, C_ICON);
    fill_circle(B, bx, by, 8, C_PANEL);
    draw_icon(B, wish_icon(G.s.wish), bx, by, 4);
}

static void draw_bar(const band_t *B, int x, int y, int w, int v, uint8_t c)
{
    rect(B, x, y, w, 3, C_BAR_BG);
    rect(B, x, y, w * v / 100, 3, c);
}

/* one line of a help page (markup in help.c) */
static int help_icon(char c)
{
    switch (c) {
    case 'F': return IC_FOODS;
    case 'D': return IC_DICE;
    case 'S': return IC_SPEAKER;
    case 'B': return IC_BOOK;
    case 'P': return IC_PARTY;
    case 'H': return IC_HEART;
    case 'M': return IC_MOON;
    default: return IC_HELP;
    }
}

static void help_line(const band_t *B, const char *s, int x0, int y)
{
    const char *bar = strchr(s, '|');
    if (bar) {   /* two columns: the input, then what he does */
        char l[24];
        int n = (int)(bar - s) < 23 ? (int)(bar - s) : 23;
        memcpy(l, s, (size_t)n);
        l[n] = 0;
        draw_text(B, l, LC + 1 - text_width(l), y, C_ICON);
        draw_text(B, bar + 1, LC + 5, y, C_HEARD);
        return;
    }
    int w = 0;   /* a character 6 px, an icon two characters, a bar four */
    for (const char *p = s; *p; p++) {
        if ((*p == '@' || *p == '%') && p[1]) { w += *p == '@' ? 12 : 24; p++; }
        else w += PIXFONT_ADV;
    }
    int x = LC - w / 2;
    char run[24];
    int rn = 0;
    for (const char *p = s;; p++) {
        bool tok = (*p == '@' || *p == '%') && p[1];
        if (*p && !tok) {
            if (rn < 23) run[rn++] = *p;
            continue;
        }
        if (rn) {
            run[rn] = 0;
            draw_text(B, run, x, y, C_SAY);
            x += rn * PIXFONT_ADV;
            rn = 0;
        }
        if (!*p) break;
        if (*p == '@') {
            draw_icon(B, help_icon(p[1]), x + 5, y + 3, 4);
            x += 12;
        } else {
            int k = p[1] - '1';
            uint8_t v = k == 0 ? G.s.tummy : k == 1 ? G.s.fun : G.s.zip;
            draw_bar(B, x + 1, y + 2, 22, v, k == 0 ? C_ORANGE : k == 1 ? C_HEART : C_CYAN);
            x += 24;
        }
        p++;
    }
}

/* the help card: title, six lines, a dot per page */
static void draw_help(const band_t *B)
{
    const help_page_t *p = help_page(G.help_page);
    int x0 = LC - 55, y0 = LC - 46, w = 110, h = 86;   /* as wide as the round glass allows */
    rect(B, x0, y0, w, h, C_PANEL);
    frame(B, x0, y0, w, h, C_PANEL_HI);
    draw_text(B, p->title, LC - text_width(p->title) / 2, y0 + 4, C_GOLD);
    for (int i = 0; i < 6; i++)
        if (p->line[i] && p->line[i][0]) help_line(B, p->line[i], x0, y0 + 16 + i * 10);
    int n = help_count(), dx = LC - (n * 4 - 2) / 2;
    for (int i = 0; i < n; i++) rect(B, dx + i * 4, y0 + h - 7, 2, 2, i == G.help_page ? C_GOLD : C_PANEL_HI);
}

static bool draw_menu_is_full(panel_t p)
{
    return p == PANEL_EVO || p == PANEL_WORDS || p == PANEL_SETUP;
}

static void draw_btn_box(const band_t *B, int x, int y, int w, int h, uint8_t bg, uint8_t ed, const char *lbl, uint8_t tc)
{
    rect(B, x, y, w, h, bg);
    frame(B, x, y, w, h, ed);
    if (lbl && lbl[0]) {
        int tw = text_width(lbl);
        draw_text(B, lbl, x + (w - tw) / 2, y + (h - 7) / 2, tc);
    }
}

/* Minimal top HUD: Stage/Evo title + Call ! + slim Evo XP micro-bar (need bars live in the 3 round button rings!) */
static void draw_tamagotchi_hud(const band_t *B)
{
    char top[20];
    uint8_t tcol = C_GOLD;
    if (G.listening) {
        snprintf(top, sizeof(top), "LISTENING");
        tcol = C_CYAN;
    } else if (G.thinking) {
        snprintf(top, sizeof(top), "THINKING");
        tcol = C_GOLD;
    } else if (G.s.stage >= STAGE_ANCIENT) {
        static const char *const ON[] = {"OLDIE", "OLD SIR", "OLD GREM", "OLD CHEF", "OLD STAR", "OLD GRAN", "OLD DUST"};
        int fi = G.s.form < FORM_COUNT ? G.s.form : 0;
        snprintf(top, sizeof(top), "%.8s", ON[fi]);
        tcol = C_CREAM;
    } else if (G.s.stage == STAGE_ELDER) {
        int need = evo_need_for_stage(STAGE_ELDER);
        snprintf(top, sizeof(top), "SR %d/%d", G.s.evo_xp, need);
        tcol = (G.evo_flash_t > 0 && (((int)(G.t * 10)) & 1)) ? C_WHITE : C_ICE;
    } else if (G.s.stage == STAGE_GROWN) {
        snprintf(top, sizeof(top), "%.10s", evo_form_name(G.s.form));
        tcol = (G.s.form == FORM_SOFTIE) ? C_HEART : (G.s.form == FORM_WOBBLER) ? C_CYAN : C_GOLD;
    } else {
        static const char *const STN[] = {"EGG", "BABY", "KID", "TEEN", "ADULT"};
        int need = evo_need_for_stage(G.s.stage);
        snprintf(top, sizeof(top), "%s %d/%d", STN[G.s.stage < 5 ? G.s.stage : 4], G.s.evo_xp, need);
        tcol = (G.evo_flash_t > 0 && (((int)(G.t * 10)) & 1)) ? C_WHITE : C_GOLD;
    }
    int tx = LC - text_width(top) / 2;
    draw_text(B, top, tx, 11, tcol);

    /* Subtle cyan mic-ready dot cleanly left of top HUD text (never overlaps long form titles!) */
    if (!G.listening && !G.thinking && game_wants_passive()) {
        int dx = tx - 5;
        if (dx < LC - 34) dx = LC - 34;
        fill_circle(B, dx, 15, 2, C_CYAN);
    }

    /* Steady crisp attention call '!' safely inside circular bezel (awake only, zero flicker/tile churn) */
    bool call = (G.pr != PR_ASLEEP) &&
                (G.ask != ASK_NONE || props_of(P_PLOP) > 0 || G.s.tummy < 35 || G.s.fun < 35 || G.s.zip < 20);
    if (call) {
        fill_circle(B, LC + 29, 16, 4, C_RED);
        draw_text(B, "!", LC + 27, 13, C_WHITE);
    }

    /* Live mic-level bar while listening, pulsing bar while thinking, else slim gold Evo XP bar */
    if (G.listening) {
        int lv = (int)lroundf(gfx_clampf(plat_mic_level() * 1.6f, 0.05f, 1.0f) * 56.0f);
        rect(B, LC - 28, 20, 56, 3, C_BAR_BG);
        rect(B, LC - lv / 2, 20, lv, 3, C_CYAN);
    } else if (G.thinking) {
        int pos = ((int)(G.t * 48.0f)) % 40;
        rect(B, LC - 28, 20, 56, 3, C_BAR_BG);
        rect(B, LC - 28 + pos, 20, 16, 3, C_GOLD);
    } else if (G.s.stage < STAGE_ANCIENT) {
        int need = evo_need_for_stage(G.s.stage);
        int pct = (need <= 0) ? 100 : (G.s.evo_xp * 100 / need);
        rect(B, LC - 26, 20, 52, 2, C_BAR_BG);
        if (pct > 0) rect(B, LC - 26, 20, (52 * pct) / 100, 2, (G.s.stage >= STAGE_ELDER) ? C_ICE : C_GOLD);
    }
}

/* Precomputed circular ring lookup table for DOCK_BTN_R (ZERO per-frame atan2f/sqrtf math!) */
static uint8_t s_arc_lut[2 * DOCK_BTN_R + 1][2 * DOCK_BTN_R + 1];
static bool s_arc_lut_ready;

static void arc_lut_init(void)
{
    const int r = DOCK_BTN_R;
    float r_out2 = (r + 0.35f) * (r + 0.35f);
    float r_in2  = (r - 2.15f) * (r - 2.15f);
    for (int j = 0; j < 2 * r + 1; j++) {
        float dy = (float)(j - r);
        for (int i = 0; i < 2 * r + 1; i++) {
            float dx = (float)(i - r);
            float d2 = dx * dx + dy * dy;
            if (d2 > r_out2 || d2 < r_in2) { s_arc_lut[j][i] = 0; continue; }
            float a = atan2f(dx, -dy);
            if (a < 0) a += 2.0f * PI_F;
            int p = 1 + (int)(a * (100.0f / (2.0f * PI_F)));
            if (p > 100) p = 100;
            s_arc_lut[j][i] = (uint8_t)p;
        }
    }
    s_arc_lut_ready = true;
}

/* Fast table-driven circular progress ring around (cx, cy), sweeping clockwise from 12 o'clock (0..100%) */
static void draw_arc_ring(const band_t *B, int cx, int cy, int pct, uint8_t fill_col, uint8_t track_col)
{
    if (!s_arc_lut_ready) arc_lut_init();
    const int r = DOCK_BTN_R;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int ya = gfx_maxi(B->y0, cy - r), yb = gfx_mini(B->y1, cy + r + 1);
    if (ya >= yb) return;
    int x0 = cx - r;
    for (int y = ya; y < yb; y++) {
        const uint8_t *row = s_arc_lut[y - (cy - r)];
        for (int i = 0; i < 2 * r + 1; i++) {
            uint8_t p = row[i];
            if (!p) continue;
            hspan(B, y, x0 + i, x0 + i + 1, (p <= pct) ? fill_col : track_col);
        }
    }
}

/* Tactile round Tamagotchi button whose circular outline ring IS its live status meter (0..100%) */
static void draw_round_btn(const band_t *B, int cx, int cy, int r, uint8_t bg, int meter_pct,
                           uint8_t fill_col, uint8_t track_col, int icon_kind, const char *lbl, uint8_t tc)
{
    fill_circle(B, cx, cy, r - 2, bg);
    draw_arc_ring(B, cx, cy, meter_pct, fill_col, track_col);
    /* Cute matching icon in upper half of the round button */
    int iy = cy - 6;
    if (icon_kind == 0) {          /* FEED: bright orange fruit dot + tiny green leaf */
        fill_circle(B, cx, iy, 3, C_ORANGE);
        hspan(B, iy - 1, cx - 1, cx, C_SHINE);
        thick_line(B, (float)cx, (float)(iy - 3), (float)(cx + 2), (float)(iy - 4), 0.5f, C_LEAF);
    } else if (icon_kind == 1) {   /* PLAY: pink heart */
        blit8(B, cx - 3, iy - 3, HEART, 7, 6, C_HEART);
    } else if (icon_kind == 2) {   /* NAP: cyan crescent moon */
        fill_circle(B, cx, iy, 3, C_CYAN);
        fill_circle(B, cx + 2, iy - 1, 2, bg);
    } else if (icon_kind == 3) {   /* WASH: sparkly clean star */
        hspan(B, iy, cx - 3, cx + 4, C_GOLD);
        rect(B, cx, iy - 3, 1, 7, C_GOLD);
        fill_circle(B, cx, iy, 1, C_WHITE);
    } else {                       /* WAKE: bright gold sun */
        fill_circle(B, cx, iy, 2, C_GOLD);
        hspan(B, iy, cx - 4, cx - 3, C_LEMON);
        hspan(B, iy, cx + 4, cx + 5, C_LEMON);
        rect(B, cx, iy - 4, 1, 1, C_LEMON);
        rect(B, cx, iy + 4, 1, 1, C_LEMON);
    }
    if (lbl && lbl[0]) {
        draw_text(B, lbl, cx - text_width(lbl) / 2, cy - 1, tc);
    }
}

/* 3 round Tamagotchi buttons hugging the bottom circular bezel; steady, crisp circular need rings (zero strobing!) */
static void draw_bottom_dock(const band_t *B)
{
    bool messy = (props_of(P_PLOP) > 0 || G.s.dust > 0);
    bool asleep = (G.pr == PR_ASLEEP);

    /* Left round button: FEED — circular ring shows FOOD (tummy 0..100%; steady red when low) */
    bool f_low = (G.s.tummy < 35);
    uint8_t f_fill = (G.panel == PANEL_FOOD) ? C_GOLD : (f_low ? C_RED : C_ORANGE);
    uint8_t f_trk  = f_low ? C_RED_SH : C_BAR_BG;
    uint8_t f_bg   = (G.panel == PANEL_FOOD) ? C_PANEL_HI : C_PANEL;
    draw_round_btn(B, DOCK_L_X, DOCK_L_Y, DOCK_BTN_R, f_bg, G.s.tummy, f_fill, f_trk, 0, "FEED",
                   (G.panel == PANEL_FOOD) ? C_GOLD : C_SAY);

    /* Center round button: PLAY — circular ring shows HAPPY (fun 0..100%; steady red when low) */
    bool p_low = (G.s.fun < 35);
    uint8_t p_fill = (G.panel == PANEL_GAMES) ? C_GOLD : (p_low ? C_RED : C_HEART);
    uint8_t p_trk  = p_low ? C_RED_SH : C_BAR_BG;
    uint8_t p_bg   = (G.panel == PANEL_GAMES) ? C_PANEL_HI : C_PANEL;
    draw_round_btn(B, DOCK_C_X, DOCK_C_Y, DOCK_BTN_R, p_bg, G.s.fun, p_fill, p_trk, 1, "PLAY",
                   (G.panel == PANEL_GAMES) ? C_GOLD : C_SAY);

    /* Right round button: NAP / WASH / WAKE — circular ring shows REST (zip 0..100%; steady green when WASH!) */
    bool r_low = (G.s.zip < 20);
    const char *c_lbl = messy ? "WASH" : (asleep ? "WAKE" : "NAP");
    int c_ic = messy ? 3 : (asleep ? 4 : 2);
    int c_pct = messy ? 100 : G.s.zip;
    uint8_t c_fill = messy ? C_LEAF : (asleep ? C_GOLD : (r_low ? C_RED : C_CYAN));
    uint8_t c_trk  = (r_low && !messy && !asleep) ? C_RED_SH : C_BAR_BG;
    uint8_t c_bg   = (messy || asleep) ? C_PANEL_HI : C_PANEL;
    uint8_t c_tc   = (messy || asleep) ? C_GOLD : C_SAY;
    draw_round_btn(B, DOCK_R_X, DOCK_R_Y, DOCK_BTN_R, c_bg, c_pct, c_fill, c_trk, c_ic, c_lbl, c_tc);
}

/* 3-tab PWR Menu header & footer shared by EVO / WORDS / SETUP */
static void draw_menu_chrome(const band_t *B, int tab)
{
    /* Clear background inside circle */
    rect(B, 0, 0, LW, LH, C_BG);
    /* Top tabs at y=22..34 (x=31..123, every corner r <= 71.7 -> ZERO circular clipping!) */
    draw_btn_box(B, 31, 22, 24, 12, tab == 0 ? C_PANEL_HI : C_PANEL, tab == 0 ? C_GOLD : C_PANEL_HI,
                 "EVO", tab == 0 ? C_GOLD : C_ICON);
    draw_btn_box(B, 57, 22, 33, 12, tab == 1 ? C_PANEL_HI : C_PANEL, tab == 1 ? C_GOLD : C_PANEL_HI,
                 "WORDS", tab == 1 ? C_GOLD : C_ICON);
    draw_btn_box(B, 92, 22, 32, 12, tab == 2 ? C_PANEL_HI : C_PANEL, tab == 2 ? C_GOLD : C_PANEL_HI,
                 "SETUP", tab == 2 ? C_GOLD : C_ICON);

    /* Bottom NEXT | BACK pills at y=118..131 (x=34..120, safely inside r <= 70) */
    draw_btn_box(B, 34, 118, 40, 13, C_PANEL, C_CYAN, "NEXT", C_WHITE);
    draw_btn_box(B, 80, 118, 40, 13, C_PANEL, C_PANEL_HI, "BACK", C_ICON);
}

static void draw_panel(const band_t *B)
{
    if (G.panel == PANEL_CLOSED) return;
    if (G.panel == PANEL_HELP) { draw_help(B); return; }

    /* Quick 4-food bar cleanly in upper sky above Chomp (y=31..53, x=23..131, all corners r <= 70.9) */
    if (G.panel == PANEL_FOOD) {
        rect(B, TRAY_X, TRAY_Y, TRAY_W, TRAY_H, C_PANEL);
        frame(B, TRAY_X, TRAY_Y, TRAY_W, TRAY_H, C_ORANGE);
        static const food_t MF[4] = {F_DOTS, F_FRUIT, F_CANDY, F_SODA};
        static const char *const ML[4] = {"DOTS", "FRT", "CAKE", "SODA"};
        static const int CX[4] = {36, 63, 91, 118};
        static const int DX[3] = {50, 77, 104};
        for (int i = 0; i < 4; i++) {
            draw_food(B, MF[i], CX[i], TRAY_Y + 7, 3);
            draw_text(B, ML[i], CX[i] - text_width(ML[i]) / 2, TRAY_Y + 13, C_SAY);
            if (i < 3) rect(B, DX[i], TRAY_Y + 1, 1, TRAY_H - 2, C_PANEL_HI);
        }
        return;
    }

    /* Quick 3-game bar cleanly in upper sky above Chomp (y=31..53, x=23..131) */
    if (G.panel == PANEL_GAMES) {
        rect(B, TRAY_X, TRAY_Y, TRAY_W, TRAY_H, C_PANEL);
        frame(B, TRAY_X, TRAY_Y, TRAY_W, TRAY_H, C_HEART);
        static const char *const GL[3] = {"L / R", "CATCH", "SAYS"};
        static const char *const GS[3] = {"GUESS", "TILT", "ACT"};
        static const int CX[3] = {41, 77, 113};
        static const int DX[2] = {59, 95};
        for (int i = 0; i < 3; i++) {
            draw_text(B, GL[i], CX[i] - text_width(GL[i]) / 2, TRAY_Y + 4, C_GOLD);
            draw_text(B, GS[i], CX[i] - text_width(GS[i]) / 2, TRAY_Y + 13, C_HEARD);
            if (i < 2) rect(B, DX[i], TRAY_Y + 1, 1, TRAY_H - 2, C_PANEL_HI);
        }
        return;
    }

    /* 2nd-button (PWR) Tab 1: EVO PATH & GOALS */
    if (G.panel == PANEL_EVO) {
        draw_menu_chrome(B, 0);
        char hdr[28];
        int need = evo_need_for_stage(G.s.stage);
        if (G.s.stage == STAGE_EGG) snprintf(hdr, sizeof(hdr), "EGG -> TAP 3X");
        else if (G.s.stage == STAGE_CHOMPLET) snprintf(hdr, sizeof(hdr), "BABY->KID %d/%d", G.s.evo_xp, need);
        else if (G.s.stage == STAGE_KID) snprintf(hdr, sizeof(hdr), "KID->TEEN %d/%d", G.s.evo_xp, need);
        else if (G.s.stage == STAGE_TEEN) snprintf(hdr, sizeof(hdr), "TEEN->ADULT %d/%d", G.s.evo_xp, need);
        else if (G.s.stage == STAGE_GROWN) snprintf(hdr, sizeof(hdr), "ADULT->SR %d/%d", G.s.evo_xp, need);
        else if (G.s.stage == STAGE_ELDER) snprintf(hdr, sizeof(hdr), "SR->OLDIE %d/%d", G.s.evo_xp, need);
        else snprintf(hdr, sizeof(hdr), "ANCIENT OLDIE!");
        draw_text(B, hdr, LC - text_width(hdr) / 2, 37, (G.s.stage >= STAGE_ELDER) ? C_ICE : C_GOLD);

        /* Main stage progress bar */
        int pct = (G.s.stage >= STAGE_ANCIENT || need <= 0) ? 100 : (G.s.evo_xp * 100 / need);
        rect(B, 25, 46, 105, 5, C_BAR_BG);
        if (pct > 0) rect(B, 25, 46, (105 * pct) / 100, 5, (G.s.stage >= STAGE_ANCIENT) ? C_CREAM : (G.s.stage >= STAGE_ELDER) ? C_ICE : C_GOLD);

        /* 4 clear action-driven Adult paths! */
        int lead = evo_leading_path();
        int maxp = 4;
        for (int i = 0; i < EVO_PATHS; i++) if (G.s.path_pts[i] > maxp) maxp = G.s.path_pts[i];
        static const char *const PN[4] = {"CHONK", "CHAMP", "SWEET", "SIR"};
        static const char *const PA[4] = {"FEED", "PLAY", "TALK", "CARE"};
        static const uint8_t PC[4] = {C_ORANGE, C_CYAN, C_HEART, C_GOLD};
        for (int i = 0; i < 4; i++) {
            int ry = 55 + i * 12;
            bool is_l = (i == lead && G.s.stage > STAGE_EGG);
            char lb[20];
            snprintf(lb, sizeof(lb), "%c%-5s %-4s", is_l ? '*' : ' ', PN[i], PA[i]);
            draw_text(B, lb, 19, ry, is_l ? C_GOLD : C_ICON);
            int bw = 38;
            int fill = (G.s.path_pts[i] * bw) / maxp;
            if (fill > bw) fill = bw;
            rect(B, 96, ry + 2, bw, 4, C_BAR_BG);
            if (fill > 0) rect(B, 96, ry + 2, fill, 4, PC[i]);
        }

        int met = 0;
        if ((G.s.forms_met >> FORM_CHONK) & 1) met++;
        if ((G.s.forms_met >> FORM_WOBBLER) & 1) met++;
        if ((G.s.forms_met >> FORM_SOFTIE) & 1) met++;
        if ((G.s.forms_met >> FORM_SIR) & 1) met++;
        char foot[28];
        snprintf(foot, sizeof(foot), "ADULTS MET: %d/4", met);
        draw_text(B, foot, LC - text_width(foot) / 2, 106, C_HEARD);
        return;
    }

    /* 2nd-button (PWR) Tab 2: EXACT VOICE WORDS CHOMP UNDERSTANDS */
    if (G.panel == PANEL_WORDS) {
        draw_menu_chrome(B, 1);
        const char *wh = (G.s.flags & FLAG_VOICE_BTN) ? "HOLD BOOT & SAY:" : "JUST SAY ANYTIME:";
        draw_text(B, wh, LC - text_width(wh) / 2, 37, C_CYAN);
        static const struct { const char *w; uint8_t c; } W[6] = {
            {"SNACK / FEED ME",    C_ORANGE},
            {"PLAY / PLAY A GAME", C_HEART},
            {"NAP / GOOD NIGHT",   C_CYAN},
            {"HELLO / HOW ARE YOU",C_GOLD},
            {"JOKE / SING / SPIN", C_SAY},
            {"I LOVE YOU / HELP",  C_SAY},
        };
        for (int i = 0; i < 6; i++) {
            draw_text(B, W[i].w, LC - text_width(W[i].w) / 2, 47 + i * 10, W[i].c);
        }
        draw_text(B, "SAY HELP ANYTIME", LC - text_width("SAY HELP ANYTIME") / 2, 108, C_DIM);
        return;
    }

    /* 2nd-button (PWR) Tab 3: SETUP (Sound / Mic Mode / New Egg / Library) */
    if (G.panel == PANEL_SETUP) {
        draw_menu_chrome(B, 2);
        static const char *const SL[3] = {"OFF", "QUIET", "LOUD"};
        for (int i = 0; i < 3; i++) {
            int bx = 20 + i * 39;
            bool sel = (i == G.volume_mode);
            draw_btn_box(B, bx, 37, 37, 15, sel ? C_PANEL_HI : C_PANEL, sel ? C_GOLD : C_PANEL_HI,
                         SL[i], sel ? C_GOLD : C_ICON);
        }
        bool mic_auto = !(G.s.flags & FLAG_VOICE_BTN);
        draw_btn_box(B, 22, 56, 110, 15, mic_auto ? C_PANEL_HI : C_PANEL,
                     mic_auto ? C_CYAN : C_PANEL_HI,
                     mic_auto ? "MIC: ALWAYS ON" : "MIC: HOLD BOOT",
                     mic_auto ? C_CYAN : C_ICON);
        draw_btn_box(B, 24, 75, 106, 15, G.reset_confirm ? C_RED_SH : C_PANEL,
                     G.reset_confirm ? C_GOLD : C_RED,
                     G.reset_confirm ? "TAP TO CONFIRM!" : "NEW EGG (RESET)",
                     G.reset_confirm ? C_WHITE : C_SAY);
        draw_btn_box(B, 26, 94, 102, 15, C_PANEL, C_GOLD, "GAME LIBRARY", C_GOLD);
        return;
    }
}

static void draw_hint(const band_t *B)
{
    if (G.hint_until < G.t || !G.hint[0]) return;
    if (G.panel != PANEL_CLOSED || s_nlines > 0) return;
    int y = 29;
    int maxc = row_chars(y) - 1;
    if (maxc < 10) maxc = 10;
    const char *p = G.hint;
    int len = (int)strlen(p);
    if (len <= maxc) {
        draw_text(B, p, LC - text_width(p) / 2, y, C_HEARD);
        return;
    }
    int cut = 0;
    for (int i = 0; i <= maxc && p[i]; i++) if (p[i] == ' ') cut = i;
    int take = cut > 0 ? cut : maxc;
    char l1[28];
    if (take > 27) take = 27;
    memcpy(l1, p, (size_t)take);
    l1[take] = 0;
    const char *l2 = p + take;
    while (*l2 == ' ') l2++;
    draw_text(B, l1, LC - text_width(l1) / 2, y, C_HEARD);
    if (*l2) draw_text(B, l2, LC - text_width(l2) / 2, y + 9, C_HEARD);
}

/* ------------------------------------------------------------------ the frame */

static float s_last_t;

static void draw_zzz(const band_t *B, uint8_t c)
{
    for (int i = 0; i < 3; i++) {
        float p = fmodf(G.t * 0.35f + i / 3.0f, 1.0f);
        int x = LC + (int)G.c.x + (int)(G.c.R * 0.55f) + (int)(p * 20);
        int y = LC + (int)G.c.y - (int)(G.c.R * 0.8f) - (int)(p * 30);
        draw_text(B, "Z", x, y, p > 0.15f && p < 0.85f ? c : C_ZZZ_DK);
    }
}

void game_draw(const band_t *B)
{
    if (B->y0 == 0) {   /* once per frame */
        float dt = G.t - s_last_t;
        s_last_t = G.t;
        mouth_update(dt > 0 ? dt : 0.016f);
        int mode = (G.panel == PANEL_FOOD || G.panel == PANEL_GAMES) ? 2 : (captions_top() ? 1 : 0);
        if (G.game != GAME_NONE && G.panel == PANEL_CLOSED) mode = G.c.y > -8 ? 3 : 4;
        if (s_cap.dirty || mode != s_cap_mode) layout_captions(mode);
    }
    if (G.pr == PR_PAUSE) return;

    /* Full-screen 2nd-button (PWR) Menu overlays cleanly over everything */
    if (draw_menu_is_full(G.panel)) {
        draw_panel(B);
        draw_ring(B);
        return;
    }

    if (G.pr == PR_EGG) {
        draw_text(B, "CHOMP PET", LC - text_width("CHOMP PET") / 2, 18, C_GOLD);
        draw_text(B, "TAP EGG TO HATCH", LC - text_width("TAP EGG TO HATCH") / 2, 32, C_HEARD);
        draw_egg(B);
        for (int i = 0; i < MAXP; i++) if (G.p[i].alive) draw_prop(B, &G.p[i]);
        char cr[16];
        snprintf(cr, sizeof(cr), "CRACKS %d/3", G.hatch_hits);
        draw_text(B, cr, LC - text_width(cr) / 2, 105, C_SAY);
        draw_btn_box(B, EGG_SOUND_X, EGG_SOUND_Y, EGG_SOUND_W, EGG_SOUND_H, C_PANEL, C_PANEL_HI,
                     "PWR: SETUP", C_ICON);
        return;
    }

    /* Main Tamagotchi Habitat: 3 round bottom buttons act as the stage Chomp sits/stands ON TOP OF! */
    if (G.game == GAME_NONE) {
        draw_tamagotchi_hud(B);
        draw_bottom_dock(B);
    }
    for (int i = 0; i < MAXP; i++) if (G.p[i].alive && prop_behind(&G.p[i])) draw_prop(B, &G.p[i]);
    draw_chomp(B, false);
    for (int i = 0; i < MAXP; i++) if (G.p[i].alive && !prop_behind(&G.p[i])) draw_prop(B, &G.p[i]);
    if (G.pr == PR_ASLEEP) draw_zzz(B, C_ZZZ);

    draw_ring(B);
    draw_pict(B);
    if (G.game != GAME_NONE) {
        minigame_draw(B);
    } else {
        draw_panel(B);
    }
    draw_hint(B);
    for (int i = 0; i < s_nlines; i++) draw_text(B, s_lines[i].text, s_lines[i].x, s_lines[i].y, s_lines[i].color);
}

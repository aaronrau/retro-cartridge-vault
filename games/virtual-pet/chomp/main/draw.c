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
    if (mode == 2 || mode == 5) {   /* the sound heading owns the rows above its choices */
        static const int H[2] = {16, 25}, S[3] = {58, 67, 76};
        if (mode == 2) wrap(cap[0], H, 2, C_HEARD);
        wrap(cap[1], S, 3, C_SAY);
    } else if (mode == 3 || mode == 4) {   /* a mini-game owns the score and picture rows: speech only */
        static const int S3[3] = {54, 63, 72}, S4[3] = {78, 87, 96};
        wrap(cap[1], mode == 3 ? S3 : S4, 3, C_SAY);
    } else if (mode == 1) {
        static const int H[2] = {16, 25}, S[3] = {36, 45, 54};
        wrap(cap[0], H, 2, C_HEARD);
        wrap(cap[1], S, 3, C_SAY);
    } else {
        static const int S[3] = {96, 105, 114}, H[2] = {125, 134};
        wrap(cap[1], S, 3, C_SAY);
        wrap(cap[0], H, 2, C_HEARD);
    }
}

bool captions_top(void) { return G.c.y > -8 || G.panel != PANEL_CLOSED; }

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
    int cx = LC + (int)lroundf(G.c.x + (G.egg_wobble > 0 ? sinf(G.t * 40) * 1.5f : 0)), cy = LC + (int)lroundf(G.c.y);
    float pulse = 0.5f + 0.5f * sinf(G.t * 3);
    fill_ellipse(B, cx, cy, 6 + (pulse > 0.8f), 8, C_EGG);
    fill_circle(B, cx - 2, cy - 3, 1, C_EGG_SP);
    fill_circle(B, cx + 3, cy + 1, 1, C_EGG_SP);
    fill_circle(B, cx - 1, cy + 4, 0, C_EGG_SP);
    if (G.hatch_hits >= 1) {
        thick_line(B, cx - 5, cy - 1, cx - 2, cy + 1, 0.4f, C_BROWN_DK);
        thick_line(B, cx - 2, cy + 1, cx + 1, cy - 1, 0.4f, C_BROWN_DK);
    }
    if (G.hatch_hits >= 2) {
        thick_line(B, cx + 1, cy - 1, cx + 3, cy + 1, 0.4f, C_BROWN_DK);
        thick_line(B, cx + 3, cy + 1, cx + 5, cy - 1, 0.4f, C_BROWN_DK);
    }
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
    if (c->melt > 0) {   /* a puddle: flat, then back (ease in and out) */
        sq = 0.5f * gfx_clampf(fminf((4.5f - c->melt) * 3, c->melt * 2), 0, 1);
        ax = -ux;
        ay = -uy;
    }
    if (c->freeze > 0) sq *= 0.3f;
    float rx = R, ry = R;
    if (fabsf(ax) > fabsf(ay)) { rx = R * (1 - sq); ry = R * (1 + sq * 0.6f); }
    else { ry = R * (1 - sq); rx = R * (1 + sq * 0.6f); }
    if (sq > 0) { bx += ax * R * sq * 0.6f; by += ay * R * sq * 0.6f; }
    int cx = LC + (int)lroundf(bx), cy = LC + (int)lroundf(by);
    float k = R / 36.0f;
    uint8_t col = body_colour();

    if (dark) {   /* only his eyes */
        float ex, ey;
        rot(c->th, -13 * k, -14 * k, &ex, &ey);
        draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), -1, k, true);
        rot(c->th, 13 * k, -14 * k, &ex, &ey);
        draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), 1, k, true);
        return;
    }
    if (G.prank == 3 && G.prank_until >= 0 && G.prank >= 0) {   /* back in his eggshell */
        fill_ellipse(B, cx, cy + (int)(R * 0.35f), (int)(R * 1.15f), (int)(R * 0.95f), C_EGG);
    }
    draw_ball(B, cx, cy, (int)lroundf(rx), (int)lroundf(ry), (uint8_t)col);
    /* on the cable: a striped straw from the USB-C socket (bottom of the board, so the bottom of
     * the glass) up into his mouth. Drawn over his body, under his mouth, so it goes in. */
    if (G.cable && !c->hidden) {
        float mx, my;
        rot(c->th, 0, 7 * k, &mx, &my);
        float px = LC, py = LC + JAR_R + 1, qx = cx + mx, qy = cy + my;
        float len = hypotf(qx - px, qy - py) + 1e-3f;
        thick_line(B, px, py, qx, qy, 0.8f, C_WHITE);
        for (float d = 2; d + 2 < len; d += 6)   /* red bands every 6 px */
            thick_line(B, px + (qx - px) * d / len, py + (qy - py) * d / len, px + (qx - px) * (d + 2) / len,
                       py + (qy - py) * (d + 2) / len, 0.8f, C_RED);
    }
    if (G.prank == 3 && G.prank >= 0) {
        int top = cy - (int)(R * 0.25f);
        rect(B, cx - (int)(R * 1.2f), top, (int)(R * 2.4f) + 1, (int)(R * 1.4f), C_EGG);
        for (int i = -4; i < 4; i++)
            fill_tri(B, cx + i * R * 0.3f, (float)top, cx + (i + 1) * R * 0.3f, (float)top,
                     cx + (i + 0.5f) * R * 0.3f, top - R * 0.25f, C_EGG);
        fill_circle(B, cx - (int)(R * 0.5f), cy + (int)(R * 0.4f), 1, C_EGG_SP);
    }
    /* dust: grey specks and a beard */
    if (G.s.dust) {
        for (int i = 0; i < 9; i++) {
            float a = i * 2.4f;
            int px = cx + (int)lroundf(cosf(a) * R * (0.3f + 0.07f * i)), py = cy + (int)lroundf(sinf(a) * R * (0.3f + 0.06f * i));
            fill_circle(B, px, py, 0, C_DUST);
        }
    }
    /* the face */
    if (c->face == FACE_BOTTOM) {   /* wrong side: his bottom, a ball with a cleft */
        float x0, y0, x1, y1;
        rot(c->th, 0, R * 0.15f, &x0, &y0);
        rot(c->th, 0, R * 0.95f, &x1, &y1);
        thick_line(B, cx + x0, cy + y0, cx + x1, cy + y1, fmaxf(0.5f, k * 1.2f), (uint8_t)(col + 1));
    } else if (c->face == FACE_NORMAL) {
        float ex, ey, ex2, ey2, mx, my;
        if (c->custom_face) {
            rot(c->th, c->face_off[0][0] * R, c->face_off[0][1] * R, &ex, &ey);
            rot(c->th, c->face_off[1][0] * R, c->face_off[1][1] * R, &ex2, &ey2);
            rot(c->th, c->face_off[2][0] * R, c->face_off[2][1] * R, &mx, &my);
        } else {
            rot(c->th, -13 * k, -14 * k, &ex, &ey);
            rot(c->th, 13 * k, -14 * k, &ex2, &ey2);
            rot(c->th, 0, 7 * k, &mx, &my);
        }
        if (G.prank == 0 && G.prank >= 0 && G.prank_until >= 0 && hypotf(c->x, c->y) > JAR_R - R * 0.5f) {
            /* hiding behind the rim: one eye peeks over the edge */
            float r = hypotf(c->x, c->y) + 0.01f;
            int px = LC + (int)lroundf(c->x / r * (JAR_R - 5 * k - 2)), py = LC + (int)lroundf(c->y / r * (JAR_R - 5 * k - 2));
            draw_eye(B, px, py, 1, k, false);
        } else {
            draw_eye(B, cx + (int)lroundf(ex), cy + (int)lroundf(ey), -1, k, false);
            draw_eye(B, cx + (int)lroundf(ex2), cy + (int)lroundf(ey2), 1, k, false);
            if (c->mood == MOOD_HAPPY || c->mood == MOOD_LOVE || c->mood == MOOD_LAUGH) {
                float bx1, by1, bx2, by2;
                rot(c->th, -22 * k, 1, &bx1, &by1);
                rot(c->th, 22 * k, 1, &bx2, &by2);
                fill_ellipse(B, cx + (int)bx1, cy + (int)by1, gfx_maxi(1, (int)(3 * k)), gfx_maxi(0, (int)k), C_BLUSH);
                fill_ellipse(B, cx + (int)bx2, cy + (int)by2, gfx_maxi(1, (int)(3 * k)), gfx_maxi(0, (int)k), C_BLUSH);
            }
            draw_mouth_shape(B, cx + mx, cy + my, s_mouth, k, s_smile);
            if (G.s.dust) fill_ellipse(B, cx + (int)mx, cy + (int)(my + 5 * k + 2), (int)(7 * k) + 1, (int)(6 * k) + 1, C_DUST);
            if (c->gum > 0) {   /* the bubble grows from his mouth; full size lifts him */
                int gr = (int)fmaxf(1, (c->floaty > 0 ? 1.0f : c->gum) * R * 0.75f);
                fill_circle(B, cx + (int)mx, cy + (int)my + gr / 2, gr, C_PNK);
                fill_circle(B, cx + (int)mx - gr / 3, cy + (int)my + gr / 2 - gr / 3, gfx_maxi(1, gr / 4), C_WHITE);
            }
        }
    }
    /* hat: on the top of his head */
    int hat = G.trial ? form_hat_of(G.trial_form) : G.s.hat;
    if (G.party) hat = HAT_PARTY;
    if (hat) {
        int hx = cx + (int)lroundf(ux * ry * 0.85f), hy = cy + (int)lroundf(uy * ry * 0.85f);
        draw_hat(B, hat, hx, hy, R);
    }
    /* conditions */
    if (c->fire > 0) {
        int fx = cx + (int)lroundf(ux * R * 1.05f), fy = cy + (int)lroundf(uy * R * 1.05f) - 2;
        float f = sinf(G.t * 20) * 1.5f;
        fill_ellipse(B, fx, fy, (int)(R * 0.35f), (int)(R * 0.5f + f), C_FLAME);
        fill_ellipse(B, fx, fy + 1, (int)(R * 0.18f), (int)(R * 0.28f), C_LEMON);
    }
    if (c->freeze > 0) {
        float mx, my;
        rot(c->th, 0, 10 * k, &mx, &my);
        fill_tri(B, cx + mx - 2, cy + my, cx + mx + 2, cy + my, cx + mx, cy + my + R * 0.4f, C_ICE);
    }
    if (c->uhoh > 0) {   /* sweat drops */
        int dx = cx + (int)(R * 0.9f), dy = cy - (int)(R * 0.6f) + ((int)(G.t * 6) % 3);
        fill_circle(B, dx, dy, 1, C_WATER);
    }
    if (c->queasy > 0) {
        for (int i = -1; i <= 1; i++)
            for (int j = 0; j < 4; j++)
                hspan(B, cy - (int)R - 3 - j * 2, cx + i * 5 + ((j + (int)(G.t * 4)) & 1), cx + i * 5 + ((j + (int)(G.t * 4)) & 1) + 1, C_STINK);
    }
    if (G.teen_back > 0) {   /* moving out: a crumb on a stick */
        thick_line(B, cx + R * 0.6f, cy - R * 0.2f, cx + R * 1.1f, cy - R * 0.9f, 0.5f, C_BROWN);
        fill_circle(B, cx + (int)(R * 1.1f), cy - (int)(R * 0.9f) - 2, 2, C_TAN);
    }
    if (G.prank == 2 && G.prank >= 0) {   /* BACK IN 5 SNACKS */
        /* held up on a stick, toward the middle of the jar so the glass does not cut it */
        float r = hypotf(c->x, c->y) + 0.01f;
        int px = cx - (int)lroundf(c->x / r * R * 0.5f), py = cy - (int)lroundf(c->y / r * R * 0.5f);
        int w = 52, h = 21, sx = px - w / 2, sy = py - h / 2;
        thick_line(B, px, py, cx, cy + R * 0.8f, 0.6f, C_BROWN);
        rect(B, sx, sy, w, h, C_SIGN);
        frame(B, sx, sy, w, h, C_BROWN);
        draw_text(B, "BACK IN", sx + 5, sy + 2, C_BROWN_DK);
        draw_text(B, "5 SNACKS", sx + 2, sy + 11, C_BROWN_DK);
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

static void draw_plant(const band_t *B)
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

static void draw_kevin(const band_t *B)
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

static void draw_wish(const band_t *B)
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

static void draw_panel(const band_t *B)
{
    if (G.panel == PANEL_CLOSED) return;
    if (G.panel == PANEL_HELP) { draw_help(B); return; }
    int py = LC + (G.c.y > 0 ? -36 : 30);
    if (G.panel == PANEL_BOOK) {
        int y0 = LC - 40;
        rect(B, LC - 56, y0, 112, 80, C_PANEL);
        frame(B, LC - 56, y0, 112, 80, C_PANEL_HI);
        for (int i = 0; i < 2; i++) rect(B, LC + 44 + i * 4, y0 + 4, 2, 2, i == G.book_page ? C_GOLD : C_PANEL_HI);
        if (G.book_page == 1) {   /* the hoard */
            char l[32];
            snprintf(l, sizeof(l), "HOARD %d/%d", hoard_count(), T_COUNT);
            draw_text(B, l, LC - text_width(l) / 2, y0 + 4, C_GOLD);
            for (int t = 0; t < T_COUNT; t++) {
                int x = LC - 45 + (t % 6) * 18, y = y0 + 22 + (t / 6) * 16;
                frame(B, x - 7, y - 6, 15, 13, C_PANEL_HI);
                if ((G.s.hoard >> t) & 1) draw_trinket(B, t, x, y);
                else draw_text(B, "?", x - 2, y - 3, C_DIM);
            }
            snprintf(l, sizeof(l), "VISITORS %d/%d", visitors_seen_count(), VIS_COUNT - 1);
            draw_text(B, l, LC - 50, y0 + 52, C_ICON);
            snprintf(l, sizeof(l), "NOTES %d LAWS %d", G.s.notes, G.s.laws);
            draw_text(B, l, LC - 50, y0 + 62, C_ICON);
            if (G.s.kevins) {
                snprintf(l, sizeof(l), "FOUND KEVIN %d", G.s.kevins);
                draw_text(B, l, LC - 50, y0 + 70, C_KEVIN);
            }
            return;
        }
        static const char *const ST[] = {"EGG", "BABY", "KID", "TEEN", "GROWN"};
        static const char *const FM[] = {"", "SIR CHOMPS", "GREMLIN", "CHONK", "WOBBLER", "SOFTIE", "DUST BUNNY"};
        char l[32];
        int foods = 0, forms = 0;
        for (int f = 0; f < F_COUNT; f++) foods += (G.s.foods_found >> f) & 1;
        for (int f = 1; f < FORM_COUNT; f++) forms += (G.s.forms_met >> f) & 1;
        snprintf(l, sizeof(l), "%s %s", ST[G.s.stage < 5 ? G.s.stage : 4], G.s.form < FORM_COUNT ? FM[G.s.form] : "");
        draw_text(B, l, LC - text_width(l) / 2, y0 + 4, C_GOLD);
        snprintf(l, sizeof(l), "NAPS %d", G.s.naps);
        draw_text(B, l, LC - 50, y0 + 15, C_ICON);
        snprintf(l, sizeof(l), "FOODS %d/%d", foods, F_COUNT);
        draw_text(B, l, LC - 50, y0 + 25, C_ICON);
        snprintf(l, sizeof(l), "FORMS %d/6", forms);
        draw_text(B, l, LC - 50, y0 + 35, C_ICON);
        snprintf(l, sizeof(l), "BURPS %lu", (unsigned long)G.s.burps);
        draw_text(B, l, LC - 50, y0 + 45, C_ICON);
        draw_food(B, F_DOTS, LC - 46, y0 + 60, 3);
        draw_bar(B, LC - 40, y0 + 59, 20, G.s.tummy, C_ORANGE);
        blit8(B, LC - 15, y0 + 57, HEART, 7, 6, C_HEART);
        draw_bar(B, LC - 6, y0 + 59, 20, G.s.fun, C_HEART);
        draw_icon(B, IC_MOON, LC + 20, y0 + 60, 3);
        draw_bar(B, LC + 26, y0 + 59, 20, G.s.zip, C_CYAN);
        for (int f = 0; f < F_COUNT; f++)
            if ((G.s.foods_found >> f) & 1) draw_food(B, f, LC - 45 + f * 9, y0 + 71, 2);
        return;
    }
    rect(B, LC - 64, py - 11, 128, 22, C_PANEL);
    frame(B, LC - 64, py - 11, 128, 22, C_PANEL_HI);
    if (G.panel == PANEL_SOUND) {
        draw_text(B, "SOUND", LC - text_width("SOUND") / 2, py - 22, C_GOLD);
        static const char *const LABEL[] = {"OFF", "QUIET", "LOUD"};
        for (int i = 0; i < 3; i++) {
            int x = LC - 62 + 124 * i / 3;
            if (i == G.volume_mode) rect(B, x + 1, py - 9, 39, 18, C_PANEL_HI);
            draw_text(B, LABEL[i], x + 20 - text_width(LABEL[i]) / 2, py - 3,
                      i == G.volume_mode ? C_GOLD : C_ICON);
        }
        int ly = py < LC ? py + 15 : py - 34;
        rect(B, LC - 38, ly, 76, 14, C_PANEL);
        frame(B, LC - 38, ly, 76, 14, C_GOLD);
        draw_text(B, "LIBRARY", LC - text_width("LIBRARY") / 2, ly + 4, C_GOLD);
    } else if (G.panel == PANEL_MAIN) {
        static const int IC[6] = {IC_FOODS, IC_DICE, IC_SPEAKER, IC_BOOK, IC_PARTY, IC_HELP};
        for (int i = 0; i < 6; i++) draw_icon(B, IC[i], LC - 62 + 124 * i / 6 + 10, py, 5);
        int by = py + (G.c.y > 0 ? 14 : -16);
        draw_bar(B, LC - 48, by, 26, G.s.tummy, C_ORANGE);
        draw_bar(B, LC - 13, by, 26, G.s.fun, C_HEART);
        draw_bar(B, LC + 22, by, 26, G.s.zip, C_CYAN);
    } else if (G.panel == PANEL_FOOD) {
        for (int i = 0; i < 4; i++) {
            int x = LC - 62 + 124 * i / 4 + 15;
            int f = i == 0 ? F_DOTS : G.s.pantry[i - 1];
            if (G.party && i > 0) {
                int seen = 0;
                f = F_NONE;
                for (int k = F_SODA; k < F_COUNT; k++)
                    if ((G.s.foods_found >> k) & 1 && ++seen == i) { f = k; break; }
            }
            if (f == F_NONE) frame(B, x - 5, py - 5, 11, 11, C_PANEL_HI);
            else draw_food(B, f, x, py, 5);
        }
    }
}

static void draw_hint(const band_t *B)
{
    if (G.hint_until < G.t || !G.hint[0]) return;
    if (G.panel != PANEL_CLOSED) return;
    if (((int)(G.t * 3)) % 4 == 3) return;
    bool top = G.c.y > -8;
    int y = s_nlines && s_cap_top == top ? (top ? 65 : 83) : (top ? 26 : 122);
    int maxc = row_chars(y) - 1;
    if (maxc < 10) maxc = 10;
    const char *p = G.hint;
    int len = (int)strlen(p);
    if (len <= maxc) {
        draw_text(B, p, LC - text_width(p) / 2, y, C_HEARD);
        return;
    }
    /* wrap onto two centred lines so no clue ever clips on the round glass */
    int cut = 0;
    for (int i = 0; i <= maxc && p[i]; i++) if (p[i] == ' ') cut = i;
    int take = cut > 0 ? cut : maxc;
    char l1[28];
    if (take > 27) take = 27;
    memcpy(l1, p, (size_t)take);
    l1[take] = 0;
    const char *l2 = p + take;
    while (*l2 == ' ') l2++;
    int y1 = top ? y : y - 9;
    draw_text(B, l1, LC - text_width(l1) / 2, y1, C_HEARD);
    if (*l2) draw_text(B, l2, LC - text_width(l2) / 2, y1 + 9, C_HEARD);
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
        int mode = !captions_top() ? 0 : (G.panel == PANEL_MAIN || G.panel == PANEL_FOOD || G.panel == PANEL_SOUND) && G.c.y > 0 ? 2 : 1;
        if (G.panel == PANEL_SOUND && G.c.y > 0) mode = 5;
        if (G.game != GAME_NONE && G.panel == PANEL_CLOSED) mode = G.c.y > -8 ? 3 : 4;
        if (s_cap.dirty || mode != s_cap_mode) layout_captions(mode);
    }
    if (G.pr == PR_PAUSE) return;
    bool peek = G.peek_until > G.t;
    if (G.pr == PR_ASLEEP && !peek && G.t - G.asleep_since > 60) return;   /* black */
    bool dark = G.lights_off || G.timeout_until > G.t;
    if (G.pr == PR_EGG) {
        draw_egg(B);
        for (int i = 0; i < MAXP; i++) if (G.p[i].alive) draw_prop(B, &G.p[i]);
        for (int i = 0; i < s_nlines; i++) draw_text(B, s_lines[i].text, s_lines[i].x, s_lines[i].y, s_lines[i].color);
        if (G.panel == PANEL_CLOSED) {
            const char *label = G.volume_mode == 0 ? "SOUND OFF" : G.volume_mode == 1 ? "SOUND QUIET" : "SOUND LOUD";
            rect(B, EGG_SOUND_X, EGG_SOUND_Y, EGG_SOUND_W, EGG_SOUND_H, C_PANEL);
            frame(B, EGG_SOUND_X, EGG_SOUND_Y, EGG_SOUND_W, EGG_SOUND_H, C_PANEL_HI);
            draw_text(B, label, LC - text_width(label) / 2, EGG_SOUND_Y + 6, C_ICON);
        }
        draw_panel(B);
        return;
    }
    if (dark) {
        draw_chomp(B, true);
        if (G.pr == PR_ASLEEP) draw_zzz(B, C_ZZZ_DK);
        draw_ring(B);
        if (G.pr == PR_PLAYING) draw_hint(B);
        for (int i = 0; i < s_nlines; i++) draw_text(B, s_lines[i].text, s_lines[i].x, s_lines[i].y, C_DIM);
        return;
    }
    if (G.pr == PR_ASLEEP && !peek) {   /* dim Z's for the first minute */
        draw_chomp(B, false);
        draw_zzz(B, C_ZZZ);
        return;
    }
    draw_plant(B);
    extras_draw_back(B);
    for (int i = 0; i < MAXP; i++) if (G.p[i].alive && prop_behind(&G.p[i])) draw_prop(B, &G.p[i]);
    draw_kevin(B);
    draw_chomp(B, false);
    for (int i = 0; i < MAXP; i++) if (G.p[i].alive && !prop_behind(&G.p[i])) draw_prop(B, &G.p[i]);
    extras_draw_front(B);
    if (peek) { draw_wish(B); return; }
    draw_wish(B);
    draw_ring(B);
    draw_pict(B);
    minigame_draw(B);
    draw_panel(B);
    draw_hint(B);
    if (G.panel != PANEL_BOOK && G.panel != PANEL_HELP)
        for (int i = 0; i < s_nlines; i++) draw_text(B, s_lines[i].text, s_lines[i].x, s_lines[i].y, s_lines[i].color);
}

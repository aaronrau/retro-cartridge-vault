// VENT BUDDY — Crisp 232x232 (464x464 2x AMOLED) Band Renderer.
// Purely visual, zero speech: Chomp-style glossy Pac-Man buddy with smooth RGB mood morphing,
// live 48-segment circular voice visualizer, empathetic nods, and 12 visual comedy cheer-up acts!
#include "game_int.h"

#include <stdio.h>
#include <string.h>
#include "pixfont.h"

/* ------------------------------------------------------------------ 2D band primitives */

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline uint8_t *brow(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }

static inline void hspan(const band_t *B, int y, int xa, int xb, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || y < 0 || y >= LH) return;
    if (xa < vb_xa[y]) xa = vb_xa[y];
    if (xb > vb_xb[y]) xb = vb_xb[y];
    if (xb > xa) memset(brow(B, y) + xa, c, (size_t)(xb - xa));
}

static inline void pset(const band_t *B, int x, int y, uint8_t c)
{
    if (y < B->y0 || y >= B->y1 || y < 0 || y >= LH) return;
    if (x < vb_xa[y] || x >= vb_xb[y]) return;
    brow(B, y)[x] = c;
}

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    int ya = maxi(y, B->y0), yb = mini(y + h, B->y1);
    for (int r = ya; r < yb; r++) hspan(B, r, x, x + w, c);
}

static void fill_rrect(const band_t *B, int x, int y, int w, int h, int rad, uint8_t c)
{
    int ya = maxi(y, B->y0), yb = mini(y + h, B->y1);
    for (int r = ya; r < yb; r++) {
        int inset = 0;
        int dy = (r < y + rad) ? (y + rad - r) : (r >= y + h - rad ? (r - (y + h - rad - 1)) : 0);
        if (dy > 0 && rad > 0) {
            int q = rad * rad - dy * dy;
            inset = rad - (q > 0 ? (int)sqrtf((float)q) : 0);
        }
        hspan(B, r, x + inset, x + w - inset, c);
    }
}

static void frame_rrect(const band_t *B, int x, int y, int w, int h, int rad, uint8_t c)
{
    int ya = maxi(y, B->y0), yb = mini(y + h, B->y1);
    for (int r = ya; r < yb; r++) {
        int dy = (r < y + rad) ? (y + rad - r) : (r >= y + h - rad ? (r - (y + h - rad - 1)) : 0);
        int inset = 0;
        if (dy > 0 && rad > 0) {
            int q = rad * rad - dy * dy;
            inset = rad - (q > 0 ? (int)sqrtf((float)q) : 0);
        }
        if (r == y || r == y + h - 1) {
            hspan(B, r, x + inset, x + w - inset, c);
        } else {
            pset(B, x + inset, r, c);
            pset(B, x + w - inset - 1, r, c);
        }
    }
}

static void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c)
{
    if (r < 0) return;
    int ya = maxi(B->y0, cy - r), yb = mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int q = r * r + r - dy * dy;
        if (q < 0) continue;
        int hw = (int)sqrtf((float)q);
        hspan(B, y, cx - hw, cx + hw + 1, c);
    }
}

static void ring_circle(const band_t *B, int cx, int cy, int r, int thick, uint8_t c)
{
    if (r < 1) return;
    int rin = r - thick;
    int ya = maxi(B->y0, cy - r), yb = mini(B->y1, cy + r + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        int qo = r * r + r - dy * dy;
        if (qo < 0) continue;
        int o = (int)sqrtf((float)qo);
        int qi = rin > 0 ? (rin * rin + rin - dy * dy) : -1;
        if (qi < 0) {
            hspan(B, y, cx - o, cx + o + 1, c);
        } else {
            int in = (int)sqrtf((float)qi);
            hspan(B, y, cx - o, cx - in, c);
            hspan(B, y, cx + in + 1, cx + o + 1, c);
        }
    }
}

static void fill_ellipse(const band_t *B, int cx, int cy, int rx, int ry, uint8_t c)
{
    if (rx < 0 || ry < 0) return;
    if (ry == 0) { hspan(B, cy, cx - rx, cx + rx + 1, c); return; }
    float k = 1.0f / ((ry + 0.5f) * (ry + 0.5f)), w = rx + 0.5f;
    int ya = maxi(B->y0, cy - ry), yb = mini(B->y1, cy + ry + 1);
    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        float q = 1.0f - dy * dy * k;
        if (q <= 0.0f) continue;
        int hw = (int)(w * sqrtf(q));
        hspan(B, y, cx - hw, cx + hw + 1, c);
    }
}

static void fill_tri(const band_t *B, float x0, float y0, float x1, float y1, float x2, float y2, uint8_t c)
{
    float ya = fminf(y0, fminf(y1, y2)), yb = fmaxf(y0, fmaxf(y1, y2));
    int ra = maxi(B->y0, (int)ceilf(ya - 0.5f)), rb = mini(B->y1, (int)floorf(yb + 0.5f) + 1);
    if (ra >= rb) return;
    float vx[3] = {x0, x1, x2}, vy[3] = {y0, y1, y2};
    for (int y = ra; y < rb; y++) {
        float fy = (float)y, lo = 1e9f, hi = -1e9f;
        for (int e = 0; e < 3; e++) {
            float ax = vx[e], ay = vy[e], bx = vx[(e + 1) % 3], by = vy[(e + 1) % 3];
            if (fy < fminf(ay, by) - 0.01f || fy > fmaxf(ay, by) + 0.01f) continue;
            float x = fabsf(by - ay) < 0.01f ? fminf(ax, bx) : ax + (fy - ay) * (bx - ax) / (by - ay);
            float x2b = fabsf(by - ay) < 0.01f ? fmaxf(ax, bx) : x;
            if (x < lo) lo = x;
            if (x2b < lo) lo = x2b;
            if (x > hi) hi = x;
            if (x2b > hi) hi = x2b;
        }
        if (hi >= lo) hspan(B, y, (int)lroundf(lo), (int)lroundf(hi) + 1, c);
    }
}

static void thick_line(const band_t *B, float ax, float ay, float bx, float by, float rad, uint8_t c)
{
    int ya = maxi(B->y0, (int)floorf(fminf(ay, by) - rad) - 1);
    int yb = mini(B->y1, (int)ceilf(fmaxf(ay, by) + rad) + 2);
    if (ya >= yb) return;
    int xa = maxi(0, (int)floorf(fminf(ax, bx) - rad) - 1);
    int xb = mini(LW, (int)ceilf(fmaxf(ax, bx) + rad) + 2);
    float vx = bx - ax, vy = by - ay, vv = vx * vx + vy * vy, ivv = vv > 1e-5f ? 1.0f / vv : 0.0f;
    float r2 = (rad + 0.35f) * (rad + 0.35f);
    for (int y = ya; y < yb; y++) {
        float py = (float)y - ay;
        for (int x = xa; x < xb; x++) {
            float px = (float)x - ax;
            float t = clampf((px * vx + py * vy) * ivv, 0.0f, 1.0f);
            float dx = px - t * vx, dy = py - t * vy;
            if (dx * dx + dy * dy <= r2) pset(B, x, y, c);
        }
    }
}

static void blit8_sc(const band_t *B, int x, int y, const uint8_t *rows, int w, int h, int sc, uint8_t c)
{
    if (y >= B->y1 || y + h * sc <= B->y0) return;
    for (int r = 0; r < h; r++) {
        uint8_t bits = rows[r];
        for (int sy = 0; sy < sc; sy++) {
            int yy = y + r * sc + sy;
            if (yy < B->y0 || yy >= B->y1) continue;
            for (int i = 0; i < w; i++) {
                if ((bits >> (w - 1 - i)) & 1) {
                    for (int sx = 0; sx < sc; sx++) pset(B, x + i * sc + sx, yy, c);
                }
            }
        }
    }
}

static void draw_text_sc(const band_t *B, const char *t, int x, int y, int sc, uint8_t c)
{
    if (y >= B->y1 || y + PIXFONT_H * sc <= B->y0) return;
    for (; *t; t++, x += PIXFONT_ADV * sc) {
        unsigned ch = (unsigned char)*t;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch > 32 && ch < 127) blit8_sc(B, x, y, pixfont[ch - 32], PIXFONT_W, PIXFONT_H, sc, c);
    }
}

static int text_w_sc(const char *t, int sc)
{
    int n = (int)strlen(t);
    return n ? (n * PIXFONT_ADV - 1) * sc : 0;
}

static void draw_text_cx(const band_t *B, const char *t, int cx, int y, int sc, uint8_t c)
{
    draw_text_sc(B, t, cx - text_w_sc(t, sc) / 2, y, sc, c);
}

static inline void rot2(float th, float ox, float oy, float *x, float *y)
{
    float cs = cosf(th), sn = sinf(th);
    *x = ox * cs - oy * sn;
    *y = ox * sn + oy * cs;
}

/* Crisp pixel sprites */
static const uint8_t SPR_HEART[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};
static const uint8_t SPR_STAR[7]  = {0x08, 0x08, 0x3E, 0x1C, 0x3E, 0x08, 0x08};
static const uint8_t SPR_NOTE[7]  = {0x0E, 0x0A, 0x08, 0x08, 0x38, 0x38, 0x10};

/* ------------------------------------------------------------------ Frame Snapshot Cache */

static struct {
    int   cx, cy;
    float rx, ry, R, k, th;
    float ring_cos[NSEG], ring_sin[NSEG];
    bool  ring_init;
} D;

void draw_prepare(void)
{
    if (!D.ring_init) {
        for (int i = 0; i < NSEG; i++) {
            float a = (float)i * (2.0f * PI_F / (float)NSEG) - PI_F * 0.5f;
            D.ring_cos[i] = cosf(a);
            D.ring_sin[i] = sinf(a);
        }
        D.ring_init = true;
    }
    float jx = 0.0f, jy = 0.0f;
    if (V.shiver > 0.02f) {
        jx = ((int)(V.t * 53.0f) % 3 - 1) * V.shiver * 2.4f;
        jy = ((int)(V.t * 47.0f) % 3 - 1) * V.shiver * 2.0f;
    }
    D.R  = V.R * V.scale;
    D.rx = D.R * V.sq_x;
    D.ry = D.R * V.sq_y;
    D.cx = LC + (int)lroundf(V.x + jx);
    D.cy = LC + (int)lroundf(V.y + jy);
    D.k  = D.R / 43.0f;
    D.th = V.th;
}

/* ------------------------------------------------------------------ Background & Live Voice Ring */

static void draw_backdrop(const band_t *B)
{
    /* Rich AMOLED obsidian outer field with soft emotion-colored ambient halo behind buddy */
    for (int y = B->y0; y < B->y1; y++) {
        hspan(B, y, vb_xa[y], vb_xb[y], P_BG0);
    }
    int hr = (int)(74.0f + V.listen_glow * 24.0f + sinf(V.t * 2.0f) * 3.0f);
    fill_circle(B, D.cx, D.cy, hr, P_BG1);
    fill_circle(B, D.cx, D.cy, hr * 78 / 100, P_BG2);
    if (V.listen_glow > 0.08f || V.act == ACT_BREATHE) {
        fill_circle(B, D.cx, D.cy, hr * 58 / 100, P_BG3);
    }

    /* Cozy twinkling ambient background stars (subtle, deep) */
    for (int i = 0; i < 8; i++) {
        float ang = i * 0.7854f + 0.35f;
        float rad = 76.0f + (float)((i * 19) % 22);
        int sx = LC + (int)lroundf(cosf(ang) * rad);
        int sy = LC + (int)lroundf(sinf(ang) * rad);
        if (sy < B->y0 - 2 || sy >= B->y1 + 2) continue;
        float tw = sinf(V.t * 2.2f + i * 1.7f);
        uint8_t sc = tw > 0.55f ? P_AURA_MID : P_AURA_DIM;
        pset(B, sx, sy, sc);
        if (tw > 0.75f) {
            pset(B, sx - 1, sy, P_AURA_DIM);
            pset(B, sx + 1, sy, P_AURA_DIM);
            pset(B, sx, sy - 1, P_AURA_DIM);
            pset(B, sx, sy + 1, P_AURA_DIM);
        }
    }

    /* Visual Breathing Bubble Pacer Rings (ACT_BREATHE) */
    if (V.act == ACT_BREATHE) {
        float p = V.act_t;
        float k = 0.0f;
        if (p < 3.6f)      k = 0.5f - 0.5f * cosf((p / 3.6f) * PI_F);
        else if (p < 5.2f) k = 1.0f;
        else if (p < 8.8f) k = 0.5f + 0.5f * cosf(((p - 5.2f) / 3.6f) * PI_F);
        int r1 = (int)(54.0f + 44.0f * k);
        int r2 = (int)(48.0f + 30.0f * k);
        ring_circle(B, LC, LC, r1, 2, P_MINT);
        ring_circle(B, LC, LC, r2, 1, P_CYAN);
    }
}

/* 48-segment live voice-reactive emotion halo hugging the circular AMOLED rim */
static void draw_voice_ring(const band_t *B)
{
    for (int i = 0; i < NSEG; i++) {
        float h = V.voice_ring[i];
        float r_out = 112.0f;
        float r_in  = 110.0f - h * (V.emo.speaking ? 11.0f : 3.5f);
        float c = D.ring_cos[i], s = D.ring_sin[i];
        int y_min = (int)floorf(LC + fminf(r_in * s, r_out * s)) - 2;
        int y_max = (int)ceilf(LC + fmaxf(r_in * s, r_out * s)) + 2;
        if (y_max < B->y0 || y_min >= B->y1) continue;
        uint8_t col = (!V.emo.speaking && V.act != ACT_BREATHE) ? P_AURA_DIM
                    : (h > 0.65f ? P_AURA_HI : (h > 0.34f ? P_AURA_MID : P_AURA_DIM));
        thick_line(B, LC + c * r_in, LC + s * r_in, LC + c * r_out, LC + s * r_out, 1.4f, col);
    }
}

/* ------------------------------------------------------------------ Iconic Chomp Pac-Man Buddy */

/* Glossy 3D-cel-shaded round Pac-Man ball (smooth dynamic RGB mood ramp!) */
static void draw_buddy_ball(const band_t *B, int cx, int cy, int rx, int ry)
{
    if (rx < 2 || ry < 2) return;
    int orx = rx + 1, ory = ry + 1;
    float ko = 1.0f / ((ory + 0.5f) * (ory + 0.5f));
    float ki = 1.0f / ((ry + 0.5f) * (ry + 0.5f));
    int irx = rx - 4, iry = ry - 4;
    float ksh = (iry > 2) ? (1.0f / ((iry + 0.5f) * (iry + 0.5f))) : 1.0f;
    int R = (rx + ry) / 2;
    int ya = maxi(B->y0, cy - ory), yb = mini(B->y1, cy + ory + 1);

    for (int y = ya; y < yb; y++) {
        int dy = y - cy;
        float qo = 1.0f - dy * dy * ko;
        if (qo <= 0.0f) continue;
        int ohw = (int)((orx + 0.5f) * sqrtf(qo));
        hspan(B, y, cx - ohw, cx + ohw + 1, P_BODY_OUT);

        float qi = 1.0f - dy * dy * ki;
        if (qi <= 0.0f) continue;
        int hw = (int)((rx + 0.5f) * sqrtf(qi));
        int xa = cx - hw, xb = cx + hw + 1;
        hspan(B, y, xa, xb, P_BODY_MAIN);

        /* Subtle upper-left sunlit highlight glow */
        if (dy < 0) {
            int hlx = cx - rx * 28 / 100;
            int hly = cy - ry * 28 / 100;
            int hdy = y - hly;
            int hr = R * 42 / 100;
            int hq = hr * hr - hdy * hdy;
            if (hq > 0) {
                int hhw = (int)sqrtf((float)hq);
                int hx0 = maxi(xa + 2, hlx - hhw);
                int hx1 = mini(xb - 2, hlx + hhw);
                if (hx1 > hx0) hspan(B, y, hx0, hx1, P_BODY_HI);
            }
        }

        /* Iconic Chomp lower-right crescent shade rim (4 px deep) */
        if (iry > 2 && irx > 2) {
            int ady = dy < 0 ? -dy : dy;
            int ihw = ady <= iry ? (int)((irx + 0.5f) * sqrtf(fmaxf(0.0f, 1.0f - dy * dy * ksh))) : -1;
            int lim = (R * 48) / 100;
            for (int x = xa; x < xb; x++) {
                int ax = x - cx;
                if (ihw >= 0 && ax >= -ihw && ax <= ihw) { x = cx + ihw; continue; }
                int d = ax + 2 * dy;
                if (d > lim) pset(B, x, y, P_BODY_SH);
                else if (d > lim - 14) pset(B, x, y, P_BODY_MID);
            }
        }
    }

    /* Classic Chomp glossy curved specular sparkle in upper-left! */
    int sx = cx - rx * 52 / 100;
    int sy = cy - ry * 48 / 100;
    fill_ellipse(B, sx, sy, maxi(2, rx / 9), maxi(2, ry / 13), P_BODY_SPEC);
    fill_circle(B, sx - maxi(2, rx / 11), sy + maxi(3, ry / 10), maxi(1, rx / 20), P_BODY_SPEC);
}

/* Expressive dark oval eye (side -1 left, +1 right) */
static void draw_eye(const band_t *B, int ex, int ey, int side, float k)
{
    face_expr_t f = V.face;
    int rx = maxi(2, (int)lroundf(6.5f * k));
    int ry = maxi(3, (int)lroundf(10.5f * k));
    int gx = (int)lroundf(V.gaze_x * 2.8f * k);
    int gy = (int)lroundf(V.gaze_y * 2.5f * k);

    /* Closed serene zen / breathing / squished-hug curved eyes */
    if (f == FACE_BREATHE_ZEN) {
        thick_line(B, ex - rx, ey - 1, ex, ey + 3.0f * k, 1.4f * k, P_INK);
        thick_line(B, ex, ey + 3.0f * k, ex + rx, ey - 1, 1.4f * k, P_INK);
        return;
    }
    if (f == FACE_HUG_SQUISH || f == FACE_GIGGLE) {
        /* Super cute > < or ^ ^ happy squeezed eyes! */
        thick_line(B, ex - rx, ey + 2.0f * k, ex, ey - 3.5f * k, 1.5f * k, P_INK);
        thick_line(B, ex, ey - 3.5f * k, ex + rx, ey + 2.0f * k, 1.5f * k, P_INK);
        return;
    }
    if (f == FACE_SILLY_DIZZY) {
        /* Comic spinning white eyes with orbiting pupils! */
        fill_ellipse(B, ex, ey, rx + 2, ry + 1, P_WHITE);
        ring_circle(B, ex, ey, rx + 2, 1, P_INK);
        float a = V.t * 14.0f * side;
        int px = ex + (int)lroundf(cosf(a) * (rx * 0.55f));
        int py = ey + (int)lroundf(sinf(a) * (ry * 0.45f));
        fill_circle(B, px, py, maxi(2, (int)(3.0f * k)), P_INK);
        return;
    }
    if (f == FACE_STARTLED) {
        /* Wide startled white sclera + tiny shocked pupils! */
        fill_ellipse(B, ex, ey, rx + 3, ry + 2, P_WHITE);
        fill_ellipse(B, ex + gx, ey + gy, maxi(2, rx / 2), maxi(3, ry / 2), P_INK);
        fill_circle(B, ex + gx - 1, ey + gy - 2, 1, P_WHITE);
        return;
    }
    if (f == FACE_CONCENTRATE) {
        /* Determined cross-eyed / focused scrunch (classic comedy!) */
        int cx_off = -side * (int)(2.5f * k);
        fill_ellipse(B, ex + cx_off, ey, rx, maxi(3, ry * 75 / 100), P_INK);
        fill_circle(B, ex + cx_off - 2, ey - 2, maxi(1, (int)(1.8f * k)), P_WHITE);
        thick_line(B, ex - rx - 1, ey - ry * 0.7f - side * 1.5f, ex + rx + 1, ey - ry * 0.7f + side * 1.5f, 1.4f * k, P_INK);
        return;
    }

    int ryb = (int)lroundf((float)ry * V.eye_open);
    if (ryb <= 2) {
        thick_line(B, ex - rx, ey, ex + rx, ey, 1.3f * k, P_INK);
        return;
    }

    /* Big classic Chomp glossy vertical oval eyes */
    if (f == FACE_SAD_PUPPY) {
        rx += 1;
        ryb += 2;
    }
    fill_ellipse(B, ex + gx, ey + gy, rx, ryb, P_INK);

    if (f == FACE_HAPPY) {
        /* Joyful curved smiling crescent eyes (carve lower arc with body color!) */
        fill_ellipse(B, ex + gx, ey + gy + ryb / 2 + maxi(2, (int)(4.0f * k)), rx + 3, ryb, P_BODY_MAIN);
        return;
    }

    /* Double crisp anime-cute white specular glints inside each dark eye! */
    int glint_r = (f == FACE_SAD_PUPPY) ? maxi(2, (int)(2.8f * k)) : maxi(1, (int)(2.1f * k));
    fill_circle(B, ex + gx - maxi(2, rx / 3), ey + gy - maxi(2, ryb / 2), glint_r, P_WHITE);
    if (ryb >= 6) {
        fill_circle(B, ex + gx + maxi(1, rx / 3), ey + gy + maxi(1, ryb / 3),
                    (f == FACE_SAD_PUPPY) ? 2 : 1, P_WHITE);
    }

    /* Expressive empathetic eyebrows! (side=-1 left eye: inner=+rx, outer=-rx; side=+1 right eye: inner=-rx, outer=+rx) */
    if (f == FACE_SAD_PUPPY || f == FACE_CONCERN) {
        /* Sweet compassionate puppy-dog brows: tilted UP toward center (/ \)! */
        thick_line(B, ex + side * (rx + 2), ey - ryb + 1.5f * k,
                   ex - side * (rx + 1), ey - ryb - 4.0f * k, 1.4f * k, P_BODY_OUT);
    } else if (f == FACE_SOLIDARITY) {
        /* Fierce supportive brows: angled DOWN toward center (\ /)! */
        thick_line(B, ex + side * (rx + 2), ey - ryb - 4.0f * k,
                   ex - side * (rx + 1), ey - ryb + 2.0f * k, 1.8f * k, P_INK);
    }
}

/* Expressive purely visual mouth (NEVER talks!) */
static void draw_mouth(const band_t *B, float mx, float my, float k)
{
    face_expr_t f = V.face;
    if (f == FACE_ATTENTIVE && V.emo.speaking) {
        /* Attentive tiny empathetic 'o' while hanging on your words */
        float r = (3.5f + V.emo.volume * 2.5f) * k;
        fill_ellipse(B, (int)lroundf(mx), (int)lroundf(my + 1.0f * k), (int)r, (int)(r * 0.9f), P_INK);
        return;
    }
    if (f == FACE_STARTLED) {
        /* Shocked 'O' or wind-blown grimace */
        fill_ellipse(B, (int)lroundf(mx), (int)lroundf(my + 2.0f * k), (int)(5.5f * k), (int)(7.0f * k), P_INK);
        fill_ellipse(B, (int)lroundf(mx), (int)lroundf(my + 4.5f * k), (int)(3.0f * k), (int)(2.2f * k), P_CORAL);
        return;
    }
    if (f == FACE_GIGGLE) {
        /* Big happy laughing open grin (pure visual laugh!) */
        int mw = (int)(12.0f * k);
        int mh = (int)((6.5f + 2.5f * fabsf(sinf(V.t * 18.0f))) * k);
        fill_ellipse(B, (int)lroundf(mx), (int)lroundf(my + 2.0f * k), mw, mh, P_INK);
        fill_rect(B, (int)lroundf(mx) - mw, (int)lroundf(my + 2.0f * k) - mh, mw * 2 + 1, mh, P_BODY_MAIN);
        fill_ellipse(B, (int)lroundf(mx), (int)lroundf(my + 5.0f * k), mw * 55 / 100, maxi(2, mh / 2), P_CORAL);
        return;
    }
    if (f == FACE_CONCENTRATE || f == FACE_SILLY_DIZZY) {
        /* Cute curved mouth with silly little pink tongue sticking out to the side! */
        thick_line(B, mx - 8.0f * k, my, mx + 8.0f * k, my, 1.3f * k, P_INK);
        fill_ellipse(B, (int)lroundf(mx + 5.5f * k), (int)lroundf(my + 4.0f * k),
                     (int)(3.5f * k), (int)(4.5f * k), P_HEART);
        return;
    }
    if (f == FACE_HUG_SQUISH) {
        /* Cute cat-like ":3" squished happy hug smile! */
        for (int s = -1; s <= 1; s += 2) {
            float ox = mx + s * 5.0f * k;
            thick_line(B, ox - 5.0f * k, my - 1.0f * k, ox, my + 3.0f * k, 1.3f * k, P_INK);
            thick_line(B, ox, my + 3.0f * k, ox + 5.0f * k, my - 1.0f * k, 1.3f * k, P_INK);
        }
        return;
    }

    /* Smooth parabolic smile / gentle frown line */
    float w = 11.0f * k;
    float curve = 2.5f;
    if (f == FACE_HAPPY)           { w = 13.5f * k; curve = 5.5f; }
    else if (f == FACE_CALM || f == FACE_BREATHE_ZEN) { w = 11.5f * k; curve = 4.0f; }
    else if (f == FACE_SAD_PUPPY)  { w = 8.0f * k;  curve = -2.2f; }
    else if (f == FACE_CONCERN)    { w = 8.5f * k;  curve = -1.2f; }
    else if (f == FACE_SOLIDARITY) { w = 10.0f * k; curve = -2.0f; }

    float sm = curve * k * (cosf(D.th) < 0.0f ? -1.0f : 1.0f);
    for (int i = 0; i < 8; i++) {
        float u0 = -1.0f + i * 0.25f, u1 = u0 + 0.25f;
        thick_line(B,
                   mx + u0 * w, my + sm * (0.5f - u0 * u0),
                   mx + u1 * w, my + sm * (0.5f - u1 * u1),
                   1.3f * k, P_INK);
    }
}

/* ------------------------------------------------------------------ 12 Funny Visual Props! */

/* Props rendered BEHIND buddy's body (rainbows, clouds, punching bag rope, hugging arms, feet) */
static void draw_props_back(const band_t *B)
{
    int cx = D.cx, cy = D.cy;
    float rx = D.rx, ry = D.ry, p = V.act_t;

    /* Sound-wave ear arcs next to buddy while passively listening! */
    if (V.emo.speaking && V.act == ACT_NONE) {
        int nwav = V.emo.volume > 0.55f ? 3 : 2;
        for (int s = -1; s <= 1; s += 2) {
            for (int w = 0; w < nwav; w++) {
                float ph = fmodf(V.t * 3.5f + w * 0.33f, 1.0f);
                int ox = cx + s * (int)(rx + 8.0f + ph * 18.0f);
                int oy = cy - 4;
                int wh = (int)(8.0f + ph * 10.0f);
                uint8_t col = ph < 0.5f ? P_AURA_HI : P_AURA_MID;
                thick_line(B, (float)(ox - s * 2), (float)(oy - wh), (float)ox, (float)oy, 1.2f, col);
                thick_line(B, (float)ox, (float)oy, (float)(ox - s * 2), (float)(oy + wh), 1.2f, col);
            }
        }
    }

    /* ACT_UMBRELLA: Pixel rainbow + smiling sun after sneeze clears the rain! */
    if (V.act == ACT_UMBRELLA && p >= 2.8f) {
        float rk = clampf((p - 2.8f) / 0.8f, 0.0f, 1.0f);
        static const uint8_t RBC[5] = {P_RED, P_ORANGE, P_YELLOW, P_GREEN, P_CYAN};
        int rcx = LC, rcy = LC + 12;
        for (int i = 0; i < 5; i++) {
            int rad = (int)((88 - i * 4) * rk);
            if (rad > 10 && B->y0 < rcy) {
                /* Upper arc only */
                int ya = maxi(B->y0, rcy - rad), yb = mini(B->y1, rcy);
                for (int y = ya; y < yb; y++) {
                    int dy = y - rcy;
                    int qo = rad * rad - dy * dy;
                    if (qo < 0) continue;
                    int o = (int)sqrtf((float)qo);
                    int ri = rad - 3;
                    int qi = ri * ri - dy * dy;
                    if (qi < 0) hspan(B, y, rcx - o, rcx + o + 1, RBC[i]);
                    else {
                        int in = (int)sqrtf((float)qi);
                        hspan(B, y, rcx - o, rcx - in, RBC[i]);
                        hspan(B, y, rcx + in + 1, rcx + o + 1, RBC[i]);
                    }
                }
            }
        }
        /* Smiling little golden sun peeking in upper-right! */
        int sx = LC + 44, sy = LC - 44;
        fill_circle(B, sx, sy, (int)(13.0f * rk), P_GOLD);
        fill_circle(B, sx, sy, (int)(10.0f * rk), P_YELLOW);
        if (rk > 0.7f) {
            fill_circle(B, sx - 3, sy - 2, 1, P_INK);
            fill_circle(B, sx + 3, sy - 2, 1, P_INK);
            hspan(B, sy + 2, sx - 2, sx + 3, P_INK);
        }
    }

    /* ACT_SCREEN_HUG: Big wide open stub arms stretching out to hug YOU through the watch! */
    if (V.act == ACT_SCREEN_HUG) {
        float spread = clampf(p / 0.7f, 0.0f, 1.0f);
        if (p > 4.1f) spread = clampf(1.0f - (p - 4.1f) / 0.9f, 0.0f, 1.0f);
        int wy = cy + 6 + (int)(sinf(p * 6.0f) * 3.0f);
        int ax = (int)(rx + 12.0f * spread);
        fill_ellipse(B, cx - ax, wy, (int)(14.0f * spread), (int)(10.0f * spread), P_BODY_ARM);
        fill_ellipse(B, cx + ax, wy, (int)(14.0f * spread), (int)(10.0f * spread), P_BODY_ARM);
    }

    /* ACT_DISCO_DANCE: Little kicking feet + dangling mini silver disco ball! */
    if (V.act == ACT_DISCO_DANCE) {
        int kick = (int)(sinf(p * 10.5f) * 7.0f);
        fill_ellipse(B, cx - 18, cy + (int)ry + 3 + kick, 9, 5, P_BODY_SH);
        fill_ellipse(B, cx + 18, cy + (int)ry + 3 - kick, 9, 5, P_BODY_SH);
        /* Expressive disco waving arms! */
        fill_ellipse(B, cx - (int)rx - 7, cy - 6 - kick, 7, 5, P_BODY_ARM);
        fill_ellipse(B, cx + (int)rx + 7, cy - 6 + kick, 7, 5, P_BODY_ARM);
        /* Tiny sparkling chrome disco ball hanging from top bezel! */
        int dy = 34 + (int)(sinf(p * 4.0f) * 2.0f);
        fill_rect(B, LC, 16, 1, dy - 16, P_GREY);
        fill_circle(B, LC, dy, 11, P_LGREY);
        fill_circle(B, LC - 3, dy - 3, 4, P_WHITE);
        int sp = (int)(p * 12.0f) & 3;
        fill_rect(B, LC - 6 + sp * 3, dy - 2, 2, 2, P_CYAN);
        fill_rect(B, LC + 4 - sp * 2, dy + 3, 2, 2, P_PINK);
    }

    /* ACT_HANDSTAND: Balancing stub arms planted on the bottom + kicking feet in the air! */
    if (V.act == ACT_HANDSTAND && p >= 0.5f && p < 3.4f) {
        int foot_y = cy - (int)ry - 6;
        int kick = (int)(sinf(p * 14.0f) * 5.0f);
        fill_ellipse(B, cx - 15, foot_y + kick, 8, 5, P_BODY_SH);
        fill_ellipse(B, cx + 15, foot_y - kick, 8, 5, P_BODY_SH);
        /* Two little arms pushing against the floor! */
        fill_ellipse(B, cx - 16, cy + (int)ry + 5, 6, 9, P_BODY_ARM);
        fill_ellipse(B, cx + 16, cy + (int)ry + 5, 6, 9, P_BODY_ARM);
    }

    /* ACT_PUNCHBAG: Hanging red speed-bag from top! */
    if (V.act == ACT_PUNCHBAG && p < 4.3f) {
        float fly = (p > 3.75f) ? (p - 3.75f) * 260.0f : 0.0f;
        float swing = (p > 0.7f && p < 3.75f) ? sinf((p - 0.7f) * 18.0f) * 11.0f : 0.0f;
        int bx = LC + 34 + (int)(swing + fly);
        int by = LC - 32 - (int)(fly * 0.45f);
        if (fly < 1.0f) thick_line(B, LC + 34.0f, 16.0f, (float)bx, (float)(by - 14), 1.4f, P_GREY);
        fill_ellipse(B, bx, by, 13, 17, P_RED);
        fill_ellipse(B, bx - 4, by - 5, 4, 6, P_CORAL);
        fill_rect(B, bx - 5, by - 18, 10, 4, P_BROWN);
    }

    /* ACT_CAT_EARS: Cute twitching pink-lined cat ears behind top of head! */
    if (V.act == ACT_CAT_EARS) {
        int tw = (int)(sinf(p * 12.0f) * 2.0f);
        int ey = cy - (int)(ry * 0.65f);
        fill_tri(B, (float)(cx - 34), (float)(ey + 6), (float)(cx - 12), (float)(ey - 6),
                 (float)(cx - 32 + tw), (float)(ey - 28), P_BODY_MAIN);
        fill_tri(B, (float)(cx - 30), (float)(ey + 2), (float)(cx - 16), (float)(ey - 4),
                 (float)(cx - 29 + tw), (float)(ey - 20), P_PINK);
        fill_tri(B, (float)(cx + 34), (float)(ey + 6), (float)(cx + 12), (float)(ey - 6),
                 (float)(cx + 32 - tw), (float)(ey - 28), P_BODY_MAIN);
        fill_tri(B, (float)(cx + 30), (float)(ey + 2), (float)(cx + 16), (float)(ey - 4),
                 (float)(cx + 29 - tw), (float)(ey - 20), P_PINK);
    }

    /* ACT_CLOUD_NAP: Big fluffy white cumulus cloud bed underneath Buddy! */
    if (V.act == ACT_CLOUD_NAP) {
        int cy0 = LC + 44 + (int)(sinf(p * 2.4f) * 3.0f);
        fill_circle(B, LC - 38, cy0 + 4, 18, P_LGREY);
        fill_circle(B, LC + 38, cy0 + 4, 18, P_LGREY);
        fill_circle(B, LC - 18, cy0 - 2, 22, P_WHITE);
        fill_circle(B, LC + 18, cy0 - 2, 22, P_WHITE);
        fill_circle(B, LC,      cy0 - 6, 24, P_WHITE);
        fill_rect(B, LC - 44, cy0 + 4, 88, 16, P_WHITE);
    }

    /* ACT_ROCKET_ZOOM: Parachute canopy floating above Buddy during descent (p >= 3.9s)! */
    if (V.act == ACT_ROCKET_ZOOM && p >= 3.9f) {
        int py = cy - (int)ry - 26;
        thick_line(B, (float)(cx - 22), (float)py, (float)(cx - 12), (float)(cy - (int)ry + 4), 1.0f, P_CREAM);
        thick_line(B, (float)(cx + 22), (float)py, (float)(cx + 12), (float)(cy - (int)ry + 4), 1.0f, P_CREAM);
        thick_line(B, (float)cx,        (float)py, (float)cx,        (float)(cy - (int)ry),     1.0f, P_CREAM);
        int ya = maxi(B->y0, py - 20), yb = mini(B->y1, py + 1);
        for (int y = ya; y < yb; y++) {
            float dy = (float)(y - py) / 19.5f;
            float q = 1.0f - dy * dy;
            if (q <= 0.0f) continue;
            int hw = (int)(32.0f * sqrtf(q));
            int iw = (int)(12.0f * sqrtf(q));
            hspan(B, y, cx - hw, cx + hw + 1, P_CORAL);
            hspan(B, y, cx - iw, cx + iw + 1, P_WHITE);
        }
    }

    /* ACT_SKATEBOARD: Rolling retro skateboard underneath Buddy's feet! */
    if (V.act == ACT_SKATEBOARD) {
        float flip = (p >= 1.5f && p < 2.5f) ? (p - 1.5f) : 0.0f;
        int sx = cx;
        int sy = cy + (int)ry + 10 + (int)(sinf(flip * PI_F) * 8.0f);
        int deck_h = (flip > 0.0f) ? maxi(2, (int)(fabsf(cosf(flip * PI_F * 2.0f)) * 7.0f)) : 6;
        fill_rrect(B, sx - 34, sy - deck_h / 2, 68, deck_h, 3, P_CYAN);
        fill_rect(B, sx - 28, sy - deck_h / 2 + 1, 56, maxi(1, deck_h - 3), P_PINK);
        /* Spinning skate wheels */
        fill_circle(B, sx - 20, sy + 6, 5, P_GOLD);
        fill_circle(B, sx - 20, sy + 6, 2, P_INK);
        fill_circle(B, sx + 20, sy + 6, 5, P_GOLD);
        fill_circle(B, sx + 20, sy + 6, 2, P_INK);
    }

    /* ACT_KARATE_CHOP: Fluttering ninja headband tails behind Buddy! */
    if (V.act == ACT_KARATE_CHOP) {
        int fl = (int)(sinf(p * 14.0f) * 5.0f);
        int hy = cy - (int)(ry * 0.52f);
        thick_line(B, (float)(cx - (int)rx), (float)hy, (float)(cx - (int)rx - 22), (float)(hy - 6 + fl), 3.0f, P_WHITE);
        thick_line(B, (float)(cx - (int)rx), (float)(hy + 2), (float)(cx - (int)rx - 18), (float)(hy + 8 - fl), 2.5f, P_CREAM);
    }
}

/* Props rendered IN FRONT of buddy's body (boxing gloves, fan, ice cube, balloon, juggled items, tea, umbrella, bouquet, party hat) */
static void draw_props_front(const band_t *B)
{
    int cx = D.cx, cy = D.cy;
    float rx = D.rx, ry = D.ry, p = V.act_t;

    switch (V.act) {
    case ACT_PUNCHBAG:
        if (p < 3.9f) {
            /* Oversized red boxing gloves jabbing enthusiastically! */
            float jab = (p > 0.6f) ? fmaxf(0.0f, sinf((p - 0.6f) * 11.4f)) : 0.0f;
            int gx1 = cx + (int)(rx * 0.7f + jab * 24.0f), gy1 = cy - 6 - (int)(jab * 12.0f);
            int gx2 = cx + (int)(rx * 0.4f + (1.0f - jab) * 12.0f), gy2 = cy + 12;
            fill_circle(B, gx2, gy2, 10, P_RED_DK);
            fill_rect(B, gx2 - 11, gy2 - 3, 5, 7, P_WHITE);
            fill_circle(B, gx1, gy1, 11, P_RED);
            fill_circle(B, gx1 - 3, gy1 - 3, 3, P_CORAL);
            fill_rect(B, gx1 - 12, gy1 - 3, 5, 7, P_WHITE);
        } else {
            /* Smug victorious double thumbs-up! */
            fill_circle(B, cx - (int)rx - 4, cy + 4, 7, P_BODY_ARM);
            fill_rect(B, cx - (int)rx - 6, cy - 8, 4, 9, P_BODY_ARM);
            fill_circle(B, cx + (int)rx + 4, cy + 4, 7, P_BODY_ARM);
            fill_rect(B, cx + (int)rx + 2, cy - 8, 4, 9, P_BODY_ARM);
        }
        break;

    case ACT_COOL_FAN: {
        /* Tiny yellow firefighter helmet on head (until giant ice cube drops at 2.9s!) */
        int hy = cy - (int)ry;
        if (p < 2.9f) {
            fill_ellipse(B, cx, hy - 2, 24, 11, P_GOLD);
            fill_rect(B, cx - 28, hy + 2, 56, 4, P_ORANGE);
            fill_rect(B, cx - 4, hy - 8, 8, 7, P_RED);
            fill_rect(B, cx - 2, hy - 6, 4, 3, P_WHITE);
        } else {
            /* Giant translucent cyan ice cube sitting right on buddy's shivering head! */
            int iy = hy - 22;
            fill_rrect(B, cx - 18, iy, 36, 26, 4, P_CYAN);
            fill_rrect(B, cx - 15, iy + 3, 30, 20, 3, P_SKY);
            fill_rect(B, cx - 12, iy + 5, 6, 12, P_WHITE);
            fill_rect(B, cx + 6,  iy + 7, 3, 7,  P_WHITE);
        }
        /* Spinning colorful pinwheel fan held to the right! */
        if (p < 3.6f) {
            int fx = cx + (int)rx + 16, fy = cy - 4;
            thick_line(B, (float)fx, (float)fy, (float)(fx - 8), (float)(fy + 22), 1.6f, P_BROWN);
            static const uint8_t FCOL[4] = {P_CYAN, P_WHITE, P_SKY, P_MINT};
            for (int b = 0; b < 4; b++) {
                float a = p * 18.0f + b * (PI_F * 0.5f);
                fill_tri(B, (float)fx, (float)fy,
                         fx + cosf(a) * 16.0f, fy + sinf(a) * 16.0f,
                         fx + cosf(a + 0.65f) * 12.0f, fy + sinf(a + 0.65f) * 12.0f, FCOL[b]);
            }
            fill_circle(B, fx, fy, 3, P_GOLD);
        }
        break;
    }

    case ACT_WIND_BLAST:
        if (p >= 2.5f) {
            /* Cheeky little salute hand after peeling off glass! */
            int sx = cx + (int)(rx * 0.72f), sy = cy - (int)(ry * 0.55f);
            fill_ellipse(B, sx, sy, 8, 5, P_BODY_ARM);
            thick_line(B, (float)(sx - 6), (float)sy, (float)(sx + 6), (float)(sy - 3), 2.0f, P_BODY_MAIN);
        }
        break;

    case ACT_BALLOON_POP:
        if (p < 2.75f) {
            /* Growing shiny red anger-balloon right above buddy's mouth! */
            float k = clampf(p / 2.75f, 0.05f, 1.0f);
            int br = (int)(8.0f + 30.0f * k);
            int bx = cx, by = cy - (int)ry - br + 10;
            uint8_t bc = (k > 0.78f && (((int)(p * 20.0f)) & 1)) ? P_CORAL : P_RED;
            fill_circle(B, bx, by, br, bc);
            fill_circle(B, bx - br / 3, by - br / 3, maxi(2, br / 4), P_WHITE);
            /* Balloon knot */
            fill_tri(B, (float)bx, (float)(by + br - 1), (float)(bx - 4), (float)(by + br + 5),
                     (float)(bx + 4), (float)(by + br + 5), P_RED_DK);
        }
        break;

    case ACT_JUGGLE:
        if (p < 3.25f) {
            /* 3 juggled objects arcing overhead: Star, Heart, and Rubber Duck! */
            for (int i = 0; i < 3; i++) {
                float a = p * 5.2f + i * (2.0f * PI_F / 3.0f);
                int ox = cx + (int)(cosf(a) * 44.0f);
                int oy = cy - (int)ry - 18 - (int)(fabsf(sinf(a)) * 28.0f);
                if (i == 0) {
                    blit8_sc(B, ox - 7, oy - 7, SPR_STAR, 7, 7, 2, P_GOLD);
                } else if (i == 1) {
                    blit8_sc(B, ox - 7, oy - 6, SPR_HEART, 7, 6, 2, P_HEART);
                } else {
                    /* Cute little yellow rubber duck! */
                    fill_ellipse(B, ox, oy + 2, 7, 5, P_YELLOW);
                    fill_circle(B, ox + 4, oy - 3, 4, P_YELLOW);
                    fill_rect(B, ox + 7, oy - 3, 4, 2, P_ORANGE);
                    pset(B, ox + 5, oy - 4, P_INK);
                }
            }
            /* Busy little juggling stub hands */
            int jw = (int)(sinf(p * 10.4f) * 6.0f);
            fill_ellipse(B, cx - (int)rx - 4, cy + 4 + jw, 7, 5, P_BODY_ARM);
            fill_ellipse(B, cx + (int)rx + 4, cy + 4 - jw, 7, 5, P_BODY_ARM);
        } else if (p < 4.5f) {
            /* Comic cartoon head-bump after rubber duck BONK! */
            fill_circle(B, cx, cy - (int)ry - 3, 7, P_CORAL);
            fill_circle(B, cx - 2, cy - (int)ry - 5, 2, P_WHITE);
        }
        break;

    case ACT_TEA_TIME: {
        /* Cozy terracotta mug of steaming warm tea held out toward you! */
        float slide = clampf(p / 0.7f, 0.0f, 1.0f);
        int mx = cx + (int)(rx * 0.72f + (1.0f - slide) * 40.0f);
        int my = cy + 14;
        if (p > 2.2f && p < 3.4f) my -= 8;   /* Cozy sip! */
        /* Mug handle */
        ring_circle(B, mx + 12, my + 2, 7, 2, P_CORAL);
        /* Mug body */
        fill_rrect(B, mx - 13, my - 10, 26, 24, 4, P_CORAL);
        fill_rect(B, mx - 11, my - 9, 22, 4, P_CREAM);
        fill_ellipse(B, mx, my - 8, 10, 3, P_BROWN);
        /* Cute heart decal on the mug! */
        blit8_sc(B, mx - 4, my - 1, SPR_HEART, 7, 6, 1, P_CREAM);
        /* Buddy's stub arm holding the mug! */
        fill_ellipse(B, mx - 14, my + 4, 7, 5, P_BODY_ARM);
        break;
    }

    case ACT_UMBRELLA:
        if (p < 2.85f) {
            /* Sunny yellow-and-white striped dome umbrella held cleanly to the side (face unobstructed!) */
            int ux = cx + 10, uy = cy - (int)ry - 10;
            int hx = cx + (int)rx + 4, hy = cy + 6;
            thick_line(B, (float)(ux + 12), (float)uy, (float)hx, (float)hy, 1.5f, P_BROWN);
            fill_ellipse(B, hx, hy + 2, 7, 5, P_BODY_ARM);
            int ya = maxi(B->y0, uy - 17), yb = mini(B->y1, uy + 1);
            for (int y = ya; y < yb; y++) {
                float dy = (float)(y - uy) / 16.5f;
                float q = 1.0f - dy * dy;
                if (q <= 0.0f) continue;
                int hw = (int)(36.0f * sqrtf(q));
                int iw = (int)(14.0f * sqrtf(q));
                hspan(B, y, ux - hw, ux + hw + 1, P_GOLD);
                hspan(B, y, ux - iw, ux + iw + 1, P_CREAM);
            }
            fill_circle(B, ux, uy - 17, 2, P_ORANGE);
            /* Little puffy blue-grey rain cloud above */
            fill_circle(B, LC - 14, 34, 12, P_SLATE);
            fill_circle(B, LC + 2,  30, 14, P_GREY);
            fill_circle(B, LC + 18, 34, 11, P_SLATE);
        }
        break;

    case ACT_FLOWER_POP:
        if (p < 2.25f) {
            /* World's comically microscopic tiny violin + little sawing bow! */
            int vx = cx + (int)(rx * 0.72f), vy = cy + 2;
            fill_circle(B, vx, vy + 3, 4, P_BROWN);
            fill_circle(B, vx, vy - 2, 3, P_BROWN);
            fill_rect(B, vx - 1, vy - 9, 2, 6, P_BROWN_DK);
            float saw = sinf(p * 18.0f) * 6.0f;
            thick_line(B, (float)(vx - 7 + saw), (float)(vy + 1), (float)(vx + 9 + saw), (float)(vy - 2), 0.9f, P_CREAM);
            fill_ellipse(B, cx + (int)(rx * 0.45f), cy + 12, 6, 5, P_BODY_ARM);
        } else {
            /* HUGE joyful blooming flower bouquet popping right up! */
            float pop = clampf((p - 2.25f) / 0.45f, 0.1f, 1.0f);
            int bx = cx, by = cy + 26;
            /* Paper cone wrapper */
            fill_tri(B, bx - 22.0f * pop, by - 12.0f * pop, bx + 22.0f * pop, by - 12.0f * pop,
                     (float)bx, by + 26.0f * pop, P_CREAM);
            fill_rect(B, bx - (int)(8 * pop), by + (int)(6 * pop), (int)(16 * pop), 3, P_HEART);
            /* Lush green leaves */
            fill_ellipse(B, bx - (int)(18 * pop), by - (int)(16 * pop), (int)(10 * pop), (int)(6 * pop), P_GREEN);
            fill_ellipse(B, bx + (int)(18 * pop), by - (int)(16 * pop), (int)(10 * pop), (int)(6 * pop), P_GREEN);
            /* 3 oversized vibrant pixel blooms! */
            int fy = by - (int)(22 * pop);
            /* Left pink flower */
            fill_circle(B, bx - (int)(16 * pop), fy + 4, (int)(9 * pop), P_PINK);
            fill_circle(B, bx - (int)(16 * pop), fy + 4, (int)(4 * pop), P_YELLOW);
            /* Right sky/lavender tulip */
            fill_circle(B, bx + (int)(16 * pop), fy + 4, (int)(9 * pop), P_LAVENDER);
            fill_circle(B, bx + (int)(16 * pop), fy + 4, (int)(4 * pop), P_WHITE);
            /* Center big golden sunflower! */
            fill_circle(B, bx, fy - 4, (int)(12 * pop), P_GOLD);
            fill_circle(B, bx, fy - 4, (int)(6 * pop), P_BROWN);
            /* Cute little stub arms hugging the bouquet! */
            fill_ellipse(B, bx - (int)(16 * pop), by + 4, 7, 5, P_BODY_ARM);
            fill_ellipse(B, bx + (int)(16 * pop), by + 4, 7, 5, P_BODY_ARM);
        }
        break;

    case ACT_DISCO_DANCE: {
        /* Crooked polka-dot party hat + cool retro cyan pixel shades! */
        int hy = cy - (int)ry;
        fill_tri(B, (float)(cx - 14), (float)(hy + 2), (float)(cx + 14), (float)(hy + 2),
                 (float)(cx + 6), (float)(hy - 26), P_PINK);
        fill_circle(B, cx + 6, hy - 26, 4, P_YELLOW);
        fill_circle(B, cx - 3, hy - 6, 2, P_CYAN);
        fill_circle(B, cx + 5, hy - 12, 2, P_YELLOW);
        /* Cool pixel sunglasses right over buddy's eyes! */
        int sy = cy - (int)(12.0f * D.k);
        fill_rect(B, cx - 26, sy - 6, 22, 11, P_INK);
        fill_rect(B, cx + 4,  sy - 6, 22, 11, P_INK);
        fill_rect(B, cx - 4,  sy - 3, 8,  3,  P_INK);
        fill_rect(B, cx - 23, sy - 4, 16, 7,  P_CYAN);
        fill_rect(B, cx + 7,  sy - 4, 16, 7,  P_CYAN);
        fill_rect(B, cx - 21, sy - 3, 5,  2,  P_WHITE);
        fill_rect(B, cx + 9,  sy - 3, 5,  2,  P_WHITE);
        break;
    }

    /* ---- 20 NEW COMEDY ACTION FOREGROUND PROPS ---- */
    case ACT_TABLE_FLIP: {
        if (p < 1.55f) {
            /* Neat wooden table with cute cup waiting on the right */
            int tx = cx + (int)rx + 18, ty = cy + 10;
            fill_rrect(B, tx - 24, ty, 48, 7, 2, P_BROWN);
            fill_rect(B, tx - 20, ty + 7, 5, 22, P_BROWN_DK);
            fill_rect(B, tx + 15, ty + 7, 5, 22, P_BROWN_DK);
            fill_rrect(B, tx - 6, ty - 10, 11, 10, 2, P_CREAM);
            fill_ellipse(B, cx + (int)rx + 2, ty + 8, 7, 5, P_BODY_ARM);
        } else if (p < 3.2f) {
            /* Table flipping wildly upside-down through the air! */
            float fk = (p - 1.55f);
            float tx = (float)(cx + (int)rx + 18) + fk * 58.0f;
            float ty = (float)(cy + 8) - fk * 95.0f + fk * fk * 48.0f;
            float ang = fk * 7.5f;
            float dx = cosf(ang) * 24.0f, dy = sinf(ang) * 24.0f;
            float nx = -sinf(ang) * 16.0f, ny = cosf(ang) * 16.0f;
            thick_line(B, tx - dx, ty - dy, tx + dx, ty + dy, 3.2f, P_BROWN);
            thick_line(B, tx - dx * 0.8f, ty - dy * 0.8f, tx - dx * 0.8f + nx, ty - dy * 0.8f + ny, 2.2f, P_BROWN_DK);
            thick_line(B, tx + dx * 0.8f, ty + dy * 0.8f, tx + dx * 0.8f + nx, ty + dy * 0.8f + ny, 2.2f, P_BROWN_DK);
        } else {
            /* Smug hand-dusting clap! */
            int cl = (int)(sinf(p * 18.0f) * 5.0f);
            fill_ellipse(B, cx - 10 + cl, cy + 20, 7, 5, P_BODY_ARM);
            fill_ellipse(B, cx + 10 - cl, cy + 20, 7, 5, P_BODY_ARM);
        }
        break;
    }

    case ACT_STEAM_WHISTLE: {
        /* Shiny metallic tea-kettle whistle cap bouncing on Buddy's head! */
        int bounce = (p > 0.6f && p < 3.4f) ? (int)(fabsf(sinf(p * 26.0f)) * 5.0f) : 0;
        int wy = cy - (int)ry - 8 - bounce;
        fill_rrect(B, cx - 14, wy, 28, 9, 3, P_GREY);
        fill_rect(B, cx - 9, wy - 6, 18, 7, P_LGREY);
        fill_circle(B, cx, wy - 7, 4, P_RED);
        break;
    }

    case ACT_KARATE_CHOP: {
        /* Crisp white karate headband across forehead with red rising sun dot! */
        int hy = cy - (int)(ry * 0.56f);
        fill_rect(B, cx - (int)(rx * 0.88f), hy - 3, (int)(rx * 1.76f), 7, P_WHITE);
        fill_circle(B, cx, hy, 3, P_RED);
        if (p < 1.75f) {
            /* Thick wooden plank held vertically to the right */
            int bx = cx + (int)rx + 18, by = cy + 4;
            fill_rrect(B, bx - 5, by - 28, 10, 56, 2, P_TAN);
            fill_rect(B, bx - 2, by - 24, 2, 48, P_BROWN);
        } else if (p < 3.0f) {
            /* Snapped board halves flying apart! */
            float fk = (p - 1.75f);
            int bx = cx + (int)rx + 18 + (int)(fk * 42.0f);
            fill_rrect(B, bx - 5, cy - 28 - (int)(fk * 34.0f), 10, 26, 2, P_TAN);
            fill_rrect(B, bx - 5, cy + 6  + (int)(fk * 38.0f), 10, 26, 2, P_TAN);
        } else {
            /* Shaking bright-red stinging karate chop hand! */
            int sh = (int)(sinf(p * 30.0f) * 5.0f);
            fill_ellipse(B, cx + (int)rx + 6, cy + 4 + sh, 9, 6, P_CORAL);
        }
        break;
    }

    case ACT_VOLCANO_POP: {
        /* Cute miniature pixel volcano perched right on top of Buddy's head! */
        int vy = cy - (int)ry + 2;
        fill_tri(B, (float)(cx - 22), (float)vy, (float)(cx + 22), (float)vy,
                 (float)(cx - 7), (float)(vy - 24), P_BROWN);
        fill_tri(B, (float)(cx + 22), (float)vy, (float)(cx - 7), (float)(vy - 24),
                 (float)(cx + 7), (float)(vy - 24), P_BROWN_DK);
        fill_ellipse(B, cx, vy - 23, 8, 3, (p > 1.2f) ? P_ORANGE : P_RED_DK);
        if (p > 1.7f) fill_ellipse(B, cx, vy - 24, 5, 2, P_YELLOW);
        break;
    }

    case ACT_SMASH_PILLOW: {
        if (p < 2.2f) {
            /* Fluffy white cloud pillow getting whacked! */
            int sq = (int)(fabsf(sinf(p * 14.0f)) * 5.0f);
            int px = cx + (int)rx + 12, py = cy + 4;
            fill_rrect(B, px - 16 + sq, py - 18 - sq / 2, 32 - sq * 2, 36 + sq, 9, P_WHITE);
            frame_rrect(B, px - 16 + sq, py - 18 - sq / 2, 32 - sq * 2, 36 + sq, 9, P_SKY);
            fill_ellipse(B, cx + (int)rx - 2, cy + 2, 8, 6, P_BODY_ARM);
        } else {
            /* Single silly white feather stuck right on Buddy's nose! */
            int fx = cx + 4, fy = cy + 2 + (int)(sinf(p * 6.0f) * 2.0f);
            fill_ellipse(B, fx + 5, fy - 2, 8, 3, P_WHITE);
            thick_line(B, (float)(fx - 2), (float)fy, (float)(fx + 12), (float)(fy - 3), 0.9f, P_CREAM);
        }
        break;
    }

    case ACT_BUBBLE_WRAP: {
        /* Glossy 3x3 translucent bubble-wrap sheet floating above Buddy! */
        fill_rrect(B, LC - 38, LC - 76, 76, 54, 6, P_PANEL_HI);
        frame_rrect(B, LC - 38, LC - 76, 76, 54, 6, P_CYAN);
        for (int i = 0; i < 9; i++) {
            int bx = LC - 24 + (i % 3) * 24;
            int by = LC - 62 + (i / 3) * 18;
            if (i < V.action_step) {
                /* Popped flat bubble! */
                ring_circle(B, bx, by, 5, 1, P_SLATE);
            } else {
                /* Plump unpopped shiny bubble! */
                fill_circle(B, bx, by, 7, P_CYAN);
                fill_circle(B, bx, by, 5, P_SKY);
                fill_circle(B, bx - 2, by - 2, 2, P_WHITE);
            }
        }
        /* Little poking finger arm popping the current bubble! */
        if (V.action_step < 9 && p > 0.4f) {
            int bi = V.action_step;
            int px = LC - 24 + (bi % 3) * 24;
            int py = LC - 62 + (bi / 3) * 18 + 6;
            fill_circle(B, px, py, 5, P_BODY_ARM);
        }
        break;
    }

    case ACT_SPA_CUCUMBERS: {
        /* Plush white spa headband + two crisp green cucumber slices right over eyes! */
        int hy = cy - (int)(ry * 0.65f);
        fill_rrect(B, cx - (int)(rx * 0.85f), hy - 6, (int)(rx * 1.7f), 11, 5, P_WHITE);
        fill_circle(B, cx, hy - 5, 6, P_PINK);
        int ex1 = cx - (int)(16.0f * D.k), ex2 = cx + (int)(16.0f * D.k);
        int ey  = cy - (int)(12.0f * D.k);
        fill_circle(B, ex1, ey, 11, P_GREEN_DK);
        fill_circle(B, ex1, ey, 9,  P_LIME);
        fill_circle(B, ex1, ey, 5,  P_CREAM);
        fill_circle(B, ex2, ey, 11, P_GREEN_DK);
        fill_circle(B, ex2, ey, 9,  P_LIME);
        fill_circle(B, ex2, ey, 5,  P_CREAM);
        break;
    }

    case ACT_CAT_EARS: {
        /* Cute whiskers on cheeks + bouncing pink yarn ball along the bottom! */
        for (int s = -1; s <= 1; s += 2) {
            int wx = cx + s * (int)(rx * 0.70f), wy = cy + 4;
            thick_line(B, (float)wx, (float)(wy - 3), (float)(wx + s * 16), (float)(wy - 6), 1.0f, P_INK);
            thick_line(B, (float)wx, (float)(wy + 1), (float)(wx + s * 17), (float)(wy + 1), 1.0f, P_INK);
            thick_line(B, (float)wx, (float)(wy + 5), (float)(wx + s * 15), (float)(wy + 8), 1.0f, P_INK);
        }
        int yx = LC + (int)(sinf(p * 3.8f) * 44.0f);
        int yy = LC + 54 - (int)(fabsf(sinf(p * 7.6f)) * 18.0f);
        fill_circle(B, yx, yy, 11, P_PINK);
        thick_line(B, (float)(yx - 8), (float)(yy - 4), (float)(yx + 8), (float)(yy + 4), 1.2f, P_PINK_DK);
        thick_line(B, (float)(yx - 6), (float)(yy + 6), (float)(yx + 6), (float)(yy - 6), 1.2f, P_HEART);
        break;
    }

    case ACT_MAGIC_HAT: {
        /* Tall magician's top hat + purple band + waving wand -> cute white bunny pops out! */
        int hy = cy - (int)ry + 2;
        if (p >= 2.3f) {
            float pop = clampf((p - 2.3f) / 0.45f, 0.0f, 1.0f);
            int by = hy - 22 - (int)(18.0f * pop);
            /* Tall floppy bunny ears + smiling white bunny head! */
            fill_ellipse(B, cx - 6, by - 14, 4, 11, P_WHITE);
            fill_ellipse(B, cx - 6, by - 13, 2, 7,  P_PINK);
            fill_ellipse(B, cx + 6, by - 14, 4, 11, P_WHITE);
            fill_ellipse(B, cx + 6, by - 13, 2, 7,  P_PINK);
            fill_circle(B, cx, by, 10, P_WHITE);
            fill_circle(B, cx - 3, by - 2, 1, P_INK);
            fill_circle(B, cx + 3, by - 2, 1, P_INK);
            pset(B, cx, by + 1, P_PINK);
        }
        fill_rrect(B, cx - 26, hy - 4, 52, 7, 3, P_INK);
        fill_rrect(B, cx - 18, hy - 28, 36, 26, 3, P_SLATE);
        fill_rect(B, cx - 18, hy - 10, 36, 5, P_PURPLE);
        /* Magic star wand held to the right! */
        if (p < 2.6f) {
            int wy = cy - 4 + (int)(sinf(p * 12.0f) * 8.0f);
            thick_line(B, (float)(cx + (int)rx), (float)(cy + 14), (float)(cx + (int)rx + 18), (float)(wy - 14), 1.6f, P_INK);
            blit8_sc(B, cx + (int)rx + 11, wy - 21, SPR_STAR, 7, 7, 2, P_GOLD);
        }
        break;
    }

    case ACT_BLANKET_BURRITO: {
        /* Cozy pastel striped blanket swaddling Buddy snugly around lower 70% of body! */
        int top = cy + 6;
        int rad = (int)rx + 5;
        int ya = maxi(B->y0, top), yb = mini(B->y1, cy + (int)ry + 12);
        for (int y = ya; y < yb; y++) {
            int dy = y - (cy + 4);
            float q = 1.0f - (float)(dy * dy) / (float)((rad + 6) * (rad + 6));
            if (q <= 0.0f) continue;
            int hw = (int)((float)rad * sqrtf(q));
            uint8_t col = ((y / 6) % 3 == 0) ? P_SKY : (((y / 6) % 3 == 1) ? P_CREAM : P_PINK);
            hspan(B, y, cx - hw, cx + hw + 1, col);
        }
        /* Folded cozy top blanket collar tucked under Buddy's chin! */
        fill_rrect(B, cx - (int)(rx * 0.92f), top - 2, (int)(rx * 1.84f), 9, 4, P_CREAM);
        frame_rrect(B, cx - (int)(rx * 0.92f), top - 2, (int)(rx * 1.84f), 9, 4, P_SKY);
        break;
    }

    case ACT_HOT_COCOA: {
        /* Festive red cocoa mug + bouncing white mini-marshmallows + marshmallow hat! */
        int mx = cx + (int)(rx * 0.72f), my = cy + 14;
        ring_circle(B, mx + 13, my + 2, 7, 2, P_RED);
        fill_rrect(B, mx - 14, my - 11, 28, 25, 4, P_RED);
        fill_rect(B, mx - 14, my, 28, 4, P_WHITE);
        fill_ellipse(B, mx, my - 9, 11, 4, P_BROWN_DK);
        /* 3 cute white marshmallows bobbing in the cocoa! */
        int mb = (int)(sinf(p * 6.0f) * 2.0f);
        fill_rrect(B, mx - 8, my - 13 + mb, 6, 5, 2, P_WHITE);
        fill_rrect(B, mx - 1, my - 14 - mb, 6, 5, 2, P_CREAM);
        fill_rrect(B, mx + 5, my - 12 + mb, 5, 5, 2, P_WHITE);
        /* Silly giant marshmallow perched on Buddy's head after 2.6s! */
        if (p >= 2.6f) {
            fill_rrect(B, cx - 10, cy - (int)ry - 14, 20, 15, 4, P_WHITE);
            frame_rrect(B, cx - 10, cy - (int)ry - 14, 20, 15, 4, P_CREAM);
        }
        break;
    }

    case ACT_TEDDY_HUG: {
        /* Tiny adorable pixel teddy bear hugged tightly against Buddy's chest! */
        int bx = cx + (int)(sinf(p * 3.6f) * 3.0f), by = cy + 20;
        if (p > 3.6f) by += 4;   /* Holds teddy forward toward YOU! */
        /* Ears */
        fill_circle(B, bx - 9, by - 14, 5, P_BROWN);
        fill_circle(B, bx - 9, by - 14, 2, P_TAN);
        fill_circle(B, bx + 9, by - 14, 5, P_BROWN);
        fill_circle(B, bx + 9, by - 14, 2, P_TAN);
        /* Head & belly */
        fill_circle(B, bx, by + 6, 12, P_BROWN);
        fill_circle(B, bx, by + 7, 7,  P_TAN);
        fill_circle(B, bx, by - 7, 11, P_BROWN);
        fill_ellipse(B, bx, by - 4, 5, 4, P_TAN);
        fill_circle(B, bx - 4, by - 9, 1, P_INK);
        fill_circle(B, bx + 4, by - 9, 1, P_INK);
        fill_circle(B, bx,     by - 5, 2, P_BROWN_DK);
        /* Buddy's stub arms hugging the teddy tight! */
        fill_ellipse(B, bx - 15, by + 4, 8, 6, P_BODY_ARM);
        fill_ellipse(B, bx + 15, by + 4, 8, 6, P_BODY_ARM);
        break;
    }

    case ACT_FIREFLIES: {
        /* Warm glowing golden firefly held gently in Buddy's cupped stub hands! */
        if (p > 2.2f && p < 3.8f) {
            int fx = cx, fy = cy + 16;
            fill_ellipse(B, fx - 12, fy + 2, 8, 5, P_BODY_ARM);
            fill_ellipse(B, fx + 12, fy + 2, 8, 5, P_BODY_ARM);
            fill_circle(B, fx, fy - 2, 7 + (((int)(p * 12.0f)) & 1), P_GOLD);
            fill_circle(B, fx, fy - 2, 4, P_LEMON);
            fill_circle(B, fx, fy - 2, 2, P_WHITE);
        }
        break;
    }

    case ACT_PEEKABOO: {
        /* Buddy covers eyes with both stub hands (0..1.7s & 2.6..3.9s), then flings wide open! */
        bool covered = (p < 1.7f) || (p >= 2.6f && p < 3.9f);
        float open = covered ? 0.0f : 1.0f;
        /* Sneaky one-eye peek right before BOO! */
        float peek_l = ((p > 1.0f && p < 1.7f) || (p > 3.3f && p < 3.9f)) ? 10.0f : 0.0f;
        int lx = cx - (int)(16.0f + open * 36.0f + peek_l);
        int rx_p = cx + (int)(16.0f + open * 36.0f);
        int hy = cy - (int)(12.0f - open * 12.0f);
        fill_circle(B, lx, hy, 12, P_BODY_ARM);
        ring_circle(B, lx, hy, 12, 1, P_BODY_OUT);
        fill_circle(B, rx_p, hy, 12, P_BODY_ARM);
        ring_circle(B, rx_p, hy, 12, 1, P_BODY_OUT);
        break;
    }

    case ACT_SKATEBOARD: {
        /* Cool backwards red baseball cap on Buddy's head! */
        int hy = cy - (int)ry + 2;
        fill_ellipse(B, cx, hy - 2, 22, 10, P_RED);
        fill_rrect(B, cx - 34, hy - 1, 20, 5, 2, P_RED_DK);   /* Backwards brim! */
        fill_circle(B, cx + 6, hy - 4, 3, P_WHITE);
        break;
    }

    case ACT_PIZZA_SLICE: {
        /* Big cheesy pepperoni pizza slice held up with melty cheese stretch! */
        int px = cx + (int)(rx * 0.65f), py = cy + 10;
        if (p > 2.2f) {
            /* Stretchy golden cheese strand from Buddy's grin to the bitten pizza! */
            thick_line(B, (float)(cx + 4), (float)(cy + 10), (float)(px - 6), (float)(py - 2), 2.5f, P_YELLOW);
        }
        /* Golden crust + triangular melty cheese slice */
        fill_tri(B, (float)(px - 18), (float)(py + 2), (float)(px + 18), (float)(py - 14),
                 (float)(px + 20), (float)(py + 16), P_YELLOW);
        thick_line(B, (float)(px + 18), (float)(py - 14), (float)(px + 20), (float)(py + 16), 3.8f, P_TAN);
        /* Pepperoni circles */
        fill_circle(B, px + 4, py - 2, 4, P_RED);
        fill_circle(B, px + 10, py + 7, 3, P_RED);
        if (p <= 2.2f) fill_circle(B, px - 5, py + 2, 3, P_RED);
        fill_ellipse(B, px + 14, py + 12, 7, 5, P_BODY_ARM);
        break;
    }

    case ACT_ROCKET_ZOOM: {
        /* Retro aviator/space goggles right over Buddy's eyes! */
        int gy = cy - (int)(11.0f * D.k);
        int gr = maxi(6, (int)(9.0f * D.k));
        fill_rect(B, cx - (int)rx, gy - 2, (int)(rx * 2.0f), 4, P_BROWN);
        fill_circle(B, cx - (int)(13.0f * D.k), gy, gr, P_GREY);
        fill_circle(B, cx - (int)(13.0f * D.k), gy, gr - 2, P_CYAN);
        fill_circle(B, cx - (int)(15.0f * D.k), gy - 2, 2, P_WHITE);
        fill_circle(B, cx + (int)(13.0f * D.k), gy, gr, P_GREY);
        fill_circle(B, cx + (int)(13.0f * D.k), gy, gr - 2, P_CYAN);
        fill_circle(B, cx + (int)(11.0f * D.k), gy - 2, 2, P_WHITE);
        break;
    }

    case ACT_BUBBLE_BLOW: {
        /* Little blue soap bubble wand held to right + giant bubble floating onto nose at 3.3..4.1s! */
        int wx = cx + (int)rx + 12, wy = cy + 2;
        thick_line(B, (float)(wx - 6), (float)(wy + 16), (float)wx, (float)wy, 1.5f, P_BLUE);
        ring_circle(B, wx + 2, wy - 6, 7, 2, P_CYAN);
        if (p > 3.1f && p < 4.1f) {
            float bk = clampf((p - 3.1f) / 0.8f, 0.2f, 1.0f);
            int br = (int)(14.0f * bk);
            ring_circle(B, cx + 6, cy + 4, br, 2, P_CYAN);
            fill_circle(B, cx + 6 - br / 3, cy + 4 - br / 3, 2, P_WHITE);
        }
        break;
    }

    case ACT_CROWN_BOW: {
        /* Shiny bejeweled golden crown that slides comically down over Buddy's eyes (1.5..3.6s)! */
        float slide = 0.0f;
        if (p > 1.2f && p < 1.6f)      slide = (p - 1.2f) / 0.4f;
        else if (p >= 1.6f && p < 3.4f) slide = 1.0f;
        else if (p >= 3.4f && p < 3.8f) slide = 1.0f - (p - 3.4f) / 0.4f;
        int cy0 = cy - (int)ry + (int)(slide * 34.0f);
        /* Dark outline behind crown so golden crown pops vividly even over yellow Buddy! */
        fill_tri(B, (float)(cx - 24), (float)(cy0 - 7), (float)(cx - 9),  (float)(cy0 - 7), (float)(cx - 19), (float)(cy0 - 24), P_BROWN_DK);
        fill_tri(B, (float)(cx - 9),  (float)(cy0 - 7), (float)(cx + 9),  (float)(cy0 - 7), (float)cx,         (float)(cy0 - 28), P_BROWN_DK);
        fill_tri(B, (float)(cx + 9),  (float)(cy0 - 7), (float)(cx + 24), (float)(cy0 - 7), (float)(cx + 19), (float)(cy0 - 24), P_BROWN_DK);
        fill_rrect(B, cx - 23, cy0 - 9, 46, 16, 4, P_BROWN_DK);
        fill_rrect(B, cx - 21, cy0 - 7, 42, 12, 3, P_GOLD);
        fill_tri(B, (float)(cx - 21), (float)(cy0 - 7), (float)(cx - 10), (float)(cy0 - 7), (float)(cx - 18), (float)(cy0 - 21), P_GOLD);
        fill_tri(B, (float)(cx - 7),  (float)(cy0 - 7), (float)(cx + 7),  (float)(cy0 - 7), (float)cx,         (float)(cy0 - 25), P_YELLOW);
        fill_tri(B, (float)(cx + 10), (float)(cy0 - 7), (float)(cx + 21), (float)(cy0 - 7), (float)(cx + 18), (float)(cy0 - 21), P_GOLD);
        fill_circle(B, cx,      cy0 - 1, 3, P_RED);
        fill_circle(B, cx - 12, cy0 - 1, 2, P_CYAN);
        fill_circle(B, cx + 12, cy0 - 1, 2, P_MINT);
        break;
    }

    default:
        break;
    }
}

/* ------------------------------------------------------------------ Particles */

static void draw_particles(const band_t *B)
{
    for (int i = 0; i < MAX_PARTS; i++) {
        const part_t *pt = &V.parts[i];
        if (pt->type == PT_NONE) continue;
        int x = LC + (int)lroundf(pt->x);
        int y = LC + (int)lroundf(pt->y);
        if (y < B->y0 - 14 || y >= B->y1 + 14) continue;

        switch (pt->type) {
        case PT_HEART:
            blit8_sc(B, x - 7, y - 6, SPR_HEART, 7, 6, pt->size > 1.1f ? 2 : 1, pt->col);
            break;
        case PT_STAR:
            blit8_sc(B, x - 4, y - 4, SPR_STAR, 7, 7, pt->size > 1.15f ? 2 : 1, pt->col);
            break;
        case PT_NOTE:
            blit8_sc(B, x - 4, y - 5, SPR_NOTE, 7, 7, 2, pt->col);
            break;
        case PT_SPARK:
            fill_circle(B, x, y, 2, pt->col);
            pset(B, x - 3, y, pt->col); pset(B, x + 3, y, pt->col);
            pset(B, x, y - 3, pt->col); pset(B, x, y + 3, pt->col);
            break;
        case PT_CONFETTI:
        case PT_PETAL:
            fill_rect(B, x - 2, y - 2, 5, 4, pt->col);
            break;
        case PT_STEAM:
        case PT_BUBBLE: {
            int br = (int)(3.0f + (pt->age / pt->life) * 4.0f);
            ring_circle(B, x, y, br, 1, pt->col);
            break;
        }
        case PT_SWEAT:
            fill_circle(B, x, y + 2, 3, P_SKY);
            fill_tri(B, (float)(x - 3), (float)(y + 1), (float)(x + 3), (float)(y + 1), (float)x, (float)(y - 5), P_SKY);
            pset(B, x - 1, y + 1, P_WHITE);
            break;
        case PT_RAIN:
            thick_line(B, (float)x, (float)y, (float)(x - 2), (float)(y + 7), 0.9f, P_SKY);
            break;
        case PT_SNOW:
            fill_rect(B, x - 2, y, 5, 1, pt->col);
            fill_rect(B, x, y - 2, 1, 5, pt->col);
            break;
        case PT_WAVE:
            fill_rect(B, x - 10, y, 20, 2, pt->col);
            break;
        case PT_DUCK:
            fill_ellipse(B, x, y + 2, 6, 4, P_YELLOW);
            fill_circle(B, x + 4, y - 2, 3, P_YELLOW);
            fill_rect(B, x + 7, y - 2, 3, 2, P_ORANGE);
            pset(B, x + 5, y - 3, P_INK);
            break;
        case PT_FEATHER:
            fill_ellipse(B, x, y, 5, 2, pt->col);
            pset(B, x - 5, y + 1, P_LGREY);
            break;
        case PT_FIREFLY:
            fill_circle(B, x, y, 3, P_GOLD);
            fill_circle(B, x, y, 1, P_WHITE);
            break;
        case PT_FLAME:
            fill_circle(B, x, y, 4, pt->col);
            fill_circle(B, x, y, 2, P_WHITE);
            break;
        case PT_PAPER:
            fill_rect(B, x - 4, y - 3, 8, 6, pt->col);
            hspan(B, y, x - 2, x + 3, P_LGREY);
            break;
        default:
            break;
        }
    }
}

/* ------------------------------------------------------------------ Minimal Visual HUD & Menu */

/* Tiny unobtrusive top Calm<->Stress pill + active mic listening dot + bottom '...' icon */
static void draw_minimal_hud(const band_t *B)
{
    /* Top visual Calm <-> Stress bar (y = 14..22, centered at LC = 116) — zero words! */
    if (B->y0 < 28) {
        int bx = LC - 26, by = 16, bw = 52, bh = 7;
        fill_rrect(B, bx - 1, by - 1, bw + 2, bh + 2, 4, P_PANEL);
        /* Left half serene mint, right half stressed lavender/coral */
        fill_rrect(B, bx + 1, by + 1, bw / 2 - 1, bh - 2, 2, P_MINT);
        fill_rrect(B, bx + bw / 2, by + 1, bw / 2 - 1, bh - 2, 2, P_CORAL);
        /* Sliding balance dot: 0 = deep calm (left), 1 = high stress (right) */
        float bal = clampf(0.5f + 0.5f * (V.emo.stress - V.emo.calmness), 0.0f, 1.0f);
        int dx = bx + 3 + (int)(bal * (float)(bw - 6));
        fill_circle(B, dx, by + bh / 2, 4, P_WHITE);
        fill_circle(B, dx, by + bh / 2, 2, P_RING_STRESS);

        /* Tiny pulsing microphone dot right beside the pill when passively hearing you! */
        uint8_t mcol = V.emo.speaking
                       ? ((((int)(V.t * 10.0f)) & 1) ? P_WHITE : P_AURA_HI)
                       : P_AURA_DIM;
        fill_circle(B, bx - 8, by + bh / 2, V.emo.speaking ? 3 : 2, mcol);
    }

    /* Bottom tiny unobtrusive '...' menu button pill (strictly inside circular safe radius!) */
    if (B->y1 > 196) {
        int mx = LC - 18, my = 200, mw = 36, mh = 15;
        fill_rrect(B, mx, my, mw, mh, 7, P_PANEL);
        frame_rrect(B, mx, my, mw, mh, 7, P_PANEL_BDR);
        fill_circle(B, LC - 7, my + 7, 2, P_LGREY);
        fill_circle(B, LC,     my + 7, 2, P_LGREY);
        fill_circle(B, LC + 7, my + 7, 2, P_LGREY);
    }
}

static void draw_algo_tuner(const band_t *B)
{
    /* Live Emotional Voice Algorithm Tuner (opened with 2nd hardware button / PWR click!) */
    fill_circle(B, LC, LC, 104, P_PANEL);
    ring_circle(B, LC, LC, 104, 2, P_BODY_MAIN);

    /* Header */
    draw_text_cx(B, "ALGO TUNER", LC, 22, 1, P_GOLD);

    /* Live real-time acoustic emotion readout pill (talk while adjusting!) */
    fill_rrect(B, 56, 33, 120, 14, 6, P_PANEL_HI);
    frame_rrect(B, 56, 33, 120, 14, 6, P_AURA_MID);
    fill_circle(B, 65, 40, 4, P_BODY_MAIN);
    char lbuf[28];
    snprintf(lbuf, sizeof(lbuf), "%-6.6s S%2d C%2d",
             emo_name(V.emo.emo),
             (int)(V.emo.stress * 99.0f),
             (int)(V.emo.calmness * 99.0f));
    draw_text_sc(B, lbuf, 73, 37, 1, P_WHITE);

    /* 4 live DSP algorithm parameter steppers (strictly inside circular safe radius!) */
    static const char *const LBLS[4] = {"GAIN", "STRESS", "PITCH", "SMOOTH"};
    static const uint8_t     COLS[4] = {P_MINT, P_CORAL, P_GOLD, P_LAVENDER};
    uint8_t vals[4] = {
        V.save.algo.mic_gain,
        V.save.algo.stress_bias,
        V.save.algo.pitch_react,
        V.save.algo.smoothing,
    };

    for (int i = 0; i < 4; i++) {
        int ry = 53 + i * 26;
        /* Left parameter label */
        draw_text_sc(B, LBLS[i], 42, ry + 7, 1, COLS[i]);

        /* '-' button (x = 84..106) */
        fill_rrect(B, 84, ry + 1, 22, 19, 6, P_PANEL_HI);
        frame_rrect(B, 84, ry + 1, 22, 19, 6, vals[i] > 1 ? COLS[i] : P_SLATE);
        fill_rect(B, 91, ry + 10, 8, 2, vals[i] > 1 ? P_WHITE : P_GREY);

        /* 5-level visual bar meter (x = 111..159) */
        for (int s = 0; s < 5; s++) {
            int sx = 111 + s * 10;
            uint8_t sc = (s < vals[i]) ? COLS[i] : P_SLATE;
            fill_rrect(B, sx, ry + 4, 8, 13, 2, sc);
        }

        /* '+' button (x = 164..186) */
        fill_rrect(B, 164, ry + 1, 22, 19, 6, P_PANEL_HI);
        frame_rrect(B, 164, ry + 1, 22, 19, 6, vals[i] < 5 ? COLS[i] : P_SLATE);
        fill_rect(B, 171, ry + 10, 8, 2, vals[i] < 5 ? P_WHITE : P_GREY);
        fill_rect(B, 174, ry + 7,  2, 8, vals[i] < 5 ? P_WHITE : P_GREY);
    }

    /* Preset cycle pill (left) + Re-Zero voice baseline pill (right) */
    fill_rrect(B, 46, 160, 80, 20, 7, P_PANEL_HI);
    frame_rrect(B, 46, 160, 80, 20, 7, P_CYAN);
    draw_text_cx(B, emo_preset_name((algo_preset_t)V.save.algo.preset), 86, 167, 1, P_CYAN);

    fill_rrect(B, 130, 160, 56, 20, 7, P_PANEL_HI);
    frame_rrect(B, 130, 160, 56, 20, 7, P_SKY);
    draw_text_cx(B, "RE-ZERO", 158, 167, 1, P_SKY);

    /* Bottom DONE button (or press PWR button again!) */
    fill_rrect(B, LC - 32, 186, 64, 19, 8, P_PANEL_ACT);
    draw_text_cx(B, "DONE", LC, 192, 1, P_INK);
}

static void draw_menu(const band_t *B)
{
    if (V.ui == UI_ALGO) {
        draw_algo_tuner(B);
        return;
    }

    /* Dark translucent-style circular card strictly inside safe zone */
    fill_circle(B, LC, LC, 102, P_PANEL);
    ring_circle(B, LC, LC, 102, 2, P_PANEL_BDR);

    if (V.ui == UI_STATS) {
        draw_text_cx(B, "MOOD LOG", LC, 26, 2, P_GOLD);

        /* Visual color-coded bars for lifetime Calm / Happy / Stressed / Angry / Sad */
        static const struct { emo_state_t e; uint8_t c; const char *lbl; } ROWS[5] = {
            {EMO_CALM,     P_MINT,     "CALM"},
            {EMO_HAPPY,    P_YELLOW,   "HAPPY"},
            {EMO_STRESSED, P_LAVENDER, "STRESS"},
            {EMO_ANGRY,    P_CORAL,    "VENT"},
            {EMO_SAD,      P_SKY,      "DOWN"},
        };
        uint32_t tot = 1;
        for (int i = 0; i < 5; i++) tot += V.save.emo_secs[ROWS[i].e];

        for (int i = 0; i < 5; i++) {
            int ry = 54 + i * 20;
            draw_text_sc(B, ROWS[i].lbl, 44, ry + 2, 1, ROWS[i].c);
            fill_rrect(B, 92, ry, 92, 11, 4, P_PANEL_HI);
            int fw = (int)((uint64_t)V.save.emo_secs[ROWS[i].e] * 88u / tot);
            if (fw < 4 && V.save.emo_secs[ROWS[i].e] > 0) fw = 4;
            if (fw > 0) fill_rrect(B, 94, ry + 2, fw, 7, 3, ROWS[i].c);
        }

        /* Compact trick/nod totals across all 32 visual gags! */
        int seen = 0;
        for (int b = 0; b < 32; b++) if (V.save.tricks_mask & (1u << b)) seen++;
        char buf[32];
        snprintf(buf, sizeof(buf), "NODS:%lu  GAGS:%d/32", (unsigned long)V.save.nods_given, seen);
        draw_text_cx(B, buf, LC, 160, 1, P_CREAM);

        fill_rrect(B, LC - 38, 178, 76, 22, 9, P_PANEL_ACT);
        draw_text_cx(B, "BACK", LC, 185, 1, P_INK);
        return;
    }

    draw_text_cx(B, "VENT BUDDY", LC, 30, 2, P_BODY_MAIN);

    const char *labels[5] = {
        "ALGO TUNER",
        "CHEER TRICK!",
        "MOOD LOG",
        "RE-ZERO VOICE",
        "LIBRARY",
    };
    static const uint8_t RCOLS[5] = {P_MINT, P_GOLD, P_SKY, P_LAVENDER, P_CORAL};

    for (int i = 0; i < 5; i++) {
        int ry = 52 + i * 26;
        int rx = 48, rw = 136, rh = 21;
        fill_rrect(B, rx, ry, rw, rh, 8, (i == 4) ? P_RED_DK : P_PANEL_HI);
        frame_rrect(B, rx, ry, rw, rh, 8, RCOLS[i]);
        draw_text_cx(B, labels[i], LC, ry + 7, 1, (i == 4) ? P_WHITE : RCOLS[i]);
    }

    /* Live mini mic indicator at bottom */
    char mbuf[28];
    snprintf(mbuf, sizeof(mbuf), "LIVE: %s", emo_name(V.emo.emo));
    draw_text_cx(B, mbuf, LC, 192, 1, P_AURA_HI);
}

/* ------------------------------------------------------------------ Master Band Draw */

void draw_band(const band_t *B)
{
    draw_backdrop(B);
    draw_voice_ring(B);

    if (V.ui != UI_BUDDY) {
        draw_menu(B);
        return;
    }

    draw_props_back(B);

    /* Draw iconic glossy Pac-Man / Chomp body! */
    draw_buddy_ball(B, D.cx, D.cy, (int)lroundf(D.rx), (int)lroundf(D.ry));

    /* Draw face (rotates smoothly with head tilt & upside-down handstand!) */
    float ex1, ey1, ex2, ey2, mx, my, bx1, by1, bx2, by2;
    float k = D.k;
    rot2(D.th, -15.5f * k, -13.0f * k, &ex1, &ey1);
    rot2(D.th,  15.5f * k, -13.0f * k, &ex2, &ey2);
    rot2(D.th,   0.0f,       9.5f * k, &mx,  &my);
    rot2(D.th, -25.0f * k,   2.5f * k, &bx1, &by1);
    rot2(D.th,  25.0f * k,   2.5f * k, &bx2, &by2);

    /* Rosy cheeks! */
    if (V.blush > 0.2f) {
        int crx = maxi(2, (int)(5.5f * k));
        int cry = maxi(2, (int)(3.0f * k));
        fill_ellipse(B, D.cx + (int)lroundf(bx1), D.cy + (int)lroundf(by1), crx, cry, P_BODY_CHEEK);
        fill_ellipse(B, D.cx + (int)lroundf(bx2), D.cy + (int)lroundf(by2), crx, cry, P_BODY_CHEEK);
    }

    draw_eye(B, D.cx + (int)lroundf(ex1), D.cy + (int)lroundf(ey1), -1, k);
    draw_eye(B, D.cx + (int)lroundf(ex2), D.cy + (int)lroundf(ey2),  1, k);
    draw_mouth(B, D.cx + mx, D.cy + my, k);

    draw_props_front(B);
    draw_particles(B);
    draw_minimal_hud(B);
}

// Shared SDL2 round-AMOLED host play window.
#include "watch_view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SDL_MAIN_HANDLED is also passed on the compile line (play.mk). */
#include <SDL.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void wv_rgb_from_palette8(uint8_t *rgb, const uint8_t *idx, int lw, int lh, int idx_stride,
                          const uint16_t *palette, int pal_count)
{
    if (!rgb || !idx || !palette || lw <= 0 || lh <= 0) return;
    if (idx_stride < lw) idx_stride = lw;
    for (int y = 0; y < lh; y++) {
        const uint8_t *row = idx + y * idx_stride;
        uint8_t *dst = rgb + (size_t)y * lw * 3;
        for (int x = 0; x < lw; x++) {
            int i = row[x];
            if (i < 0) i = 0;
            if (pal_count > 0 && i >= pal_count) i = pal_count - 1;
            uint16_t c = palette[i];
            dst[x * 3 + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            dst[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            dst[x * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
        }
    }
}

void wv_rgb_from_rgb565(uint8_t *rgb, const uint16_t *src, int lw, int lh, int src_stride)
{
    if (!rgb || !src || lw <= 0 || lh <= 0) return;
    if (src_stride < lw) src_stride = lw;
    for (int y = 0; y < lh; y++) {
        const uint16_t *row = src + y * src_stride;
        uint8_t *dst = rgb + (size_t)y * lw * 3;
        for (int x = 0; x < lw; x++) {
            uint16_t c = row[x];
            dst[x * 3 + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            dst[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            dst[x * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
        }
    }
}

/* Minimal uncompressed PNG writer (no zlib dependency). */
static uint32_t wv_crc_table[256];
static int wv_crc_ready;

static void wv_crc_init(void)
{
    if (wv_crc_ready) return;
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        wv_crc_table[n] = c;
    }
    wv_crc_ready = 1;
}

static uint32_t wv_crc(uint32_t crc, const uint8_t *buf, size_t n)
{
    wv_crc_init();
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) crc = wv_crc_table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

static void wv_be32(FILE *f, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    fwrite(b, 1, 4, f);
}

static void wv_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    wv_be32(f, n);
    fwrite(type, 1, 4, f);
    if (n && data) fwrite(data, 1, n, f);
    uint8_t *buf = malloc(4 + n);
    uint32_t c = 0;
    if (buf) {
        memcpy(buf, type, 4);
        if (n && data) memcpy(buf + 4, data, n);
        c = wv_crc(0, buf, 4 + n);
        free(buf);
    }
    wv_be32(f, c);
}

int wv_png_write(const char *path, const uint8_t *rgb, int w, int h)
{
    if (!path || !rgb || w <= 0 || h <= 0) return -1;
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13];
    ihdr[0] = (uint8_t)(w >> 24); ihdr[1] = (uint8_t)(w >> 16);
    ihdr[2] = (uint8_t)(w >> 8);  ihdr[3] = (uint8_t)w;
    ihdr[4] = (uint8_t)(h >> 24); ihdr[5] = (uint8_t)(h >> 16);
    ihdr[6] = (uint8_t)(h >> 8);  ihdr[7] = (uint8_t)h;
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    wv_chunk(f, "IHDR", ihdr, 13);

    /* Stored deflate: each scanline as a non-compressed block. */
    size_t raw_n = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(raw_n);
    if (!raw) { fclose(f); return -1; }
    for (int y = 0; y < h; y++) {
        raw[(size_t)y * (1 + (size_t)w * 3)] = 0;
        memcpy(raw + (size_t)y * (1 + (size_t)w * 3) + 1, rgb + (size_t)y * w * 3, (size_t)w * 3);
    }

    /* zlib wrapper around raw stored blocks */
    size_t max_blocks = (raw_n + 65535) / 65535;
    size_t zlen = 2 + max_blocks * (5 + 65535) + 4;
    uint8_t *z = calloc(1, zlen);
    if (!z) { free(raw); fclose(f); return -1; }
    size_t zo = 0;
    z[zo++] = 0x78; z[zo++] = 0x01; /* zlib header, stored */
    size_t off = 0;
    while (off < raw_n) {
        size_t chunk = raw_n - off;
        if (chunk > 65535) chunk = 65535;
        int last = (off + chunk >= raw_n);
        z[zo++] = (uint8_t)(last ? 1 : 0);
        z[zo++] = (uint8_t)(chunk & 0xFF);
        z[zo++] = (uint8_t)((chunk >> 8) & 0xFF);
        z[zo++] = (uint8_t)((~chunk) & 0xFF);
        z[zo++] = (uint8_t)(((~chunk) >> 8) & 0xFF);
        memcpy(z + zo, raw + off, chunk);
        zo += chunk;
        off += chunk;
    }
    /* Adler-32 of uncompressed raw */
    uint32_t a1 = 1, a2 = 0;
    for (size_t i = 0; i < raw_n; i++) {
        a1 = (a1 + raw[i]) % 65521;
        a2 = (a2 + a1) % 65521;
    }
    uint32_t adler = (a2 << 16) | a1;
    z[zo++] = (uint8_t)(adler >> 24);
    z[zo++] = (uint8_t)(adler >> 16);
    z[zo++] = (uint8_t)(adler >> 8);
    z[zo++] = (uint8_t)adler;

    wv_chunk(f, "IDAT", z, (uint32_t)zo);
    wv_chunk(f, "IEND", NULL, 0);
    free(z);
    free(raw);
    fclose(f);
    return 0;
}

static uint32_t argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static void put_px(uint32_t *dst, int ww, int wh, int x, int y, uint32_t px)
{
    if ((unsigned)x < (unsigned)ww && (unsigned)y < (unsigned)wh) dst[y * ww + x] = px;
}

/* Soft annulus ring helper (inclusive outer, exclusive? use r0..r1). */
static void fill_ring(uint32_t *dst, int ww, int wh, float cx, float cy,
                      float r0, float r1, uint32_t px)
{
    if (r1 <= r0) return;
    int y0 = (int)floorf(cy - r1) - 1, y1 = (int)ceilf(cy + r1) + 1;
    int x0 = (int)floorf(cx - r1) - 1, x1 = (int)ceilf(cx + r1) + 1;
    if (y0 < 0) y0 = 0;
    if (x0 < 0) x0 = 0;
    if (y1 > wh) y1 = wh;
    if (x1 > ww) x1 = ww;
    float r0b = r0 * r0, r1b = r1 * r1;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 >= r0b && d2 < r1b) dst[y * ww + x] = px;
        }
    }
}

static void stroke_circle(uint32_t *dst, int ww, int wh, float cx, float cy,
                          float r, float thickness, uint32_t px)
{
    if (r <= 0 || thickness <= 0) return;
    fill_ring(dst, ww, wh, cx, cy, r - thickness * 0.5f, r + thickness * 0.5f, px);
}

/* Dashed safe-radius guide (every other ~8° sector). */
static void stroke_circle_dashed(uint32_t *dst, int ww, int wh, float cx, float cy,
                                 float r, float thickness, uint32_t px)
{
    if (r <= 0) return;
    const int segs = 48;
    for (int i = 0; i < segs; i += 2) {
        float a0 = (float)(2.0 * M_PI * i / segs);
        float a1 = (float)(2.0 * M_PI * (i + 1) / segs);
        int steps = 10;
        for (int s = 0; s <= steps; s++) {
            float t = (float)s / (float)steps;
            float a = a0 + (a1 - a0) * t;
            float x = cx + cosf(a) * r;
            float y = cy + sinf(a) * r;
            int x0 = (int)floorf(x - thickness), x1 = (int)ceilf(x + thickness);
            int y0 = (int)floorf(y - thickness), y1 = (int)ceilf(y + thickness);
            for (int py = y0; py <= y1; py++)
                for (int px_ = x0; px_ <= x1; px_++) {
                    float dx = (float)px_ + 0.5f - x, dy = (float)py + 0.5f - y;
                    if (dx * dx + dy * dy <= thickness * thickness)
                        put_px(dst, ww, wh, px_, py, px);
                }
        }
    }
}

/*
 * Compose a Waveshare 1.75C-style round AMOLED host view.
 * Draw order keeps the circular device edge in front:
 *   chassis → square FB (glass bright; thin crop peek just outside glass) →
 *   black lip + metal bezel (covers square corners) → glass rim → safe guide.
 */
static void compose_device_frame(uint32_t *dst, int ww, int wh,
                                const uint8_t *rgb, int lw, int lh, int scale,
                                int pad, int view_cx, int view_cy, int view_r, int safe_r)
{
    const uint32_t chassis = argb(255, 8, 8, 10);
    for (int i = 0; i < ww * wh; i++) dst[i] = chassis;

    float cx = (float)pad + (float)view_cx * (float)scale + (float)scale * 0.5f;
    float cy = (float)pad + (float)view_cy * (float)scale + (float)scale * 0.5f;
    float glass_r = (float)view_r * (float)scale + (float)scale * 0.5f;
    float safe_px = (safe_r > 0) ? ((float)safe_r * (float)scale + (float)scale * 0.5f) : 0.0f;

    /* Thin ring just outside glass where cropped FB can still be glimpsed under the lip. */
    float crop_peek = fmaxf(2.0f, (float)scale * 0.85f);
    float black_lip = fmaxf(3.0f, (float)scale * 1.6f);
    float metal_w = fmaxf(7.0f, glass_r * 0.12f);
    float outer_r = glass_r + crop_peek + black_lip + metal_w;

    float glass_r2 = glass_r * glass_r;
    float peek_r2 = (glass_r + crop_peek) * (glass_r + crop_peek);

    /* 1) Framebuffer first — never paints past the eventual watch silhouette. */
    for (int y = 0; y < lh; y++) {
        for (int sy = 0; sy < scale; sy++) {
            int dy = pad + y * scale + sy;
            if ((unsigned)dy >= (unsigned)wh) continue;
            for (int x = 0; x < lw; x++) {
                const uint8_t *s = rgb + ((size_t)y * lw + x) * 3;
                uint8_t r = s[0], g = s[1], b = s[2];
                for (int sx = 0; sx < scale; sx++) {
                    int dx = pad + x * scale + sx;
                    if ((unsigned)dx >= (unsigned)ww) continue;
                    float px = (float)dx + 0.5f - cx;
                    float py = (float)dy + 0.5f - cy;
                    float d2 = px * px + py * py;
                    if (d2 <= glass_r2) {
                        dst[dy * ww + dx] = argb(255, r, g, b);
                    } else if (d2 <= peek_r2) {
                        /* Cropped content: muted, no loud red square. */
                        int rr = (int)(r * 0.35f);
                        int gg = (int)(g * 0.35f);
                        int bb = (int)(b * 0.38f) + 12;
                        if (rr > 255) rr = 255;
                        if (bb > 255) bb = 255;
                        dst[dy * ww + dx] = argb(255, (uint8_t)rr, (uint8_t)gg, (uint8_t)bb);
                    }
                    /* else: leave chassis — square FB corners stay hidden behind the case */
                }
            }
        }
    }

    /* 2) Device edge in front of the FB (lip + metal cover any square leftovers). */
    fill_ring(dst, ww, wh, cx, cy, outer_r, outer_r + fmaxf(3.0f, (float)scale), argb(255, 0, 0, 0));
    fill_ring(dst, ww, wh, cx, cy, glass_r + crop_peek + black_lip, outer_r, argb(255, 152, 154, 160));
    fill_ring(dst, ww, wh, cx, cy, glass_r + crop_peek + black_lip,
              glass_r + crop_peek + black_lip + fmaxf(1.5f, (float)scale * 0.5f),
              argb(255, 198, 200, 206));
    fill_ring(dst, ww, wh, cx, cy, outer_r - fmaxf(1.5f, (float)scale * 0.45f), outer_r,
              argb(255, 88, 90, 96));
    fill_ring(dst, ww, wh, cx, cy, glass_r + crop_peek, glass_r + crop_peek + black_lip,
              argb(255, 10, 10, 12));

    /* 3) Crystal rim — foremost aperture cue. */
    stroke_circle(dst, ww, wh, cx, cy, glass_r, fmaxf(1.25f, (float)scale * 0.45f),
                  argb(255, 230, 235, 245));
    if (safe_px > 0.0f && safe_px < glass_r - 1.0f) {
        stroke_circle_dashed(dst, ww, wh, cx, cy, safe_px, fmaxf(1.0f, (float)scale * 0.30f),
                             argb(255, 80, 200, 220));
    }
}

static void scale_blit_flat(uint32_t *dst, int dw, int dh, const uint8_t *rgb, int lw, int lh, int scale,
                            int cx, int cy, int r)
{
    int r2 = r * r;
    for (int y = 0; y < lh; y++) {
        for (int sy = 0; sy < scale; sy++) {
            int dy = y * scale + sy;
            if (dy >= dh) continue;
            for (int x = 0; x < lw; x++) {
                const uint8_t *s = rgb + ((size_t)y * lw + x) * 3;
                int dx0 = x - cx, dy0 = y - cy;
                uint32_t px;
                if (dx0 * dx0 + dy0 * dy0 > r2)
                    px = argb(255, 0, 0, 0);
                else
                    px = argb(255, s[0], s[1], s[2]);
                for (int sx = 0; sx < scale; sx++) {
                    int dx = x * scale + sx;
                    if (dx < dw) dst[dy * dw + dx] = px;
                }
            }
        }
    }
}

/* RGB888 framed shot (window pixels -> packed RGB). */
static void argb_to_rgb(uint8_t *rgb, const uint32_t *pix, int w, int h)
{
    for (int i = 0; i < w * h; i++) {
        uint32_t p = pix[i];
        rgb[i * 3 + 0] = (uint8_t)((p >> 16) & 0xFF);
        rgb[i * 3 + 1] = (uint8_t)((p >> 8) & 0xFF);
        rgb[i * 3 + 2] = (uint8_t)(p & 0xFF);
    }
}

static void emit(const watch_view_cfg_t *cfg, wv_ev_type_t type, float x, float y)
{
    if (!cfg->on_event) return;
    wv_ev_t e = {.type = type, .x = x, .y = y};
    cfg->on_event(cfg->userdata, &e);
}

static void map_mouse(const watch_view_cfg_t *cfg, int mx, int my, int pad, float *ox, float *oy)
{
    *ox = (float)(mx - pad) / (float)cfg->scale;
    *oy = (float)(my - pad) / (float)cfg->scale;
    if (*ox < 0) *ox = 0;
    if (*oy < 0) *oy = 0;
    if (*ox > (float)(cfg->lw - 1)) *ox = (float)(cfg->lw - 1);
    if (*oy > (float)(cfg->lh - 1)) *oy = (float)(cfg->lh - 1);
}

int watch_view_run(const watch_view_cfg_t *cfg, int argc, char **argv)
{
    if (!cfg || !cfg->render_rgb || cfg->lw <= 0 || cfg->lh <= 0) return 1;
    SDL_SetMainReady();
    int scale = cfg->scale > 0 ? cfg->scale : 1;
    float fps = cfg->fps > 1.0f ? cfg->fps : 30.0f;
    int frames_limit = 0;
    const char *shot = NULL;
    int flat = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames_limit = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) fps = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--flat")) flat = 1;
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("usage: %s [--frames N] [--shot out.png] [--fps F] [--flat]\n", argv[0]);
            printf("  mouse  touch\n  B      BOOT\n  P      PWR (hold 1.5s = power hold)\n");
            printf("  WASD/arrows  tilt\n  Esc    quit\n");
            printf("  --flat  square FB only (hide device bezel / crop dim)\n");
            return 0;
        }
    }

    int boot_tap_ms = cfg->boot_tap_ms > 0 ? cfg->boot_tap_ms : 155;
    int boot_hold_ms = cfg->boot_hold_ms > 0 ? cfg->boot_hold_ms : 160;
    int pwr_hold_ms = cfg->pwr_hold_ms > 0 ? cfg->pwr_hold_ms : 1500;
    int view_cx = cfg->view_cx ? cfg->view_cx : cfg->lw / 2;
    int view_cy = cfg->view_cy ? cfg->view_cy : cfg->lh / 2;
    int view_r = cfg->view_r > 0 ? cfg->view_r : (cfg->lw / 2 - 1);
    /* AGENTS.md: 155p UI safe radius is 72 around (77,77); glass is often VIEW_R=74. */
    int safe_r = cfg->safe_r;
    if (safe_r <= 0 && cfg->lw == 155) safe_r = 72;
    else if (safe_r <= 0) safe_r = (view_r * 72 + 74 / 2) / 74; /* proportional */

    if (cfg->init) cfg->init(cfg->userdata);

    int headless = (frames_limit > 0 && shot != NULL);
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    int dw = cfg->lw * scale, dh = cfg->lh * scale;
    float glass_r_px = (float)view_r * (float)scale + (float)scale * 0.5f;
    float metal_w = fmaxf(6.0f, glass_r_px * 0.11f);
    float black_lip = fmaxf(2.0f, (float)scale * 1.25f);
    int pad = flat ? 0 : (int)ceilf(black_lip + metal_w + fmaxf(4.0f, (float)scale));
    int ww = dw + 2 * pad, wh = dh + 2 * pad;

    if (!headless) {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
            fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
            return 2;
        }
        win = SDL_CreateWindow(cfg->title ? cfg->title : "Watch Play",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               ww, wh, SDL_WINDOW_SHOWN);
        if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 3; }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        if (!ren) { fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError()); return 4; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ww, wh);
        if (!tex) { fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError()); return 5; }
    }

    uint8_t *rgb = calloc((size_t)cfg->lw * cfg->lh * 3, 1);
    uint32_t *pix = calloc((size_t)ww * wh, sizeof(uint32_t));
    uint8_t *shot_rgb = NULL;
    if (shot) shot_rgb = calloc((size_t)ww * wh * 3, 1);
    if (!rgb || !pix || (shot && !shot_rgb)) {
        free(rgb); free(pix); free(shot_rgb);
        if (!headless) SDL_Quit();
        return 6;
    }

    wv_motion_t motion = {.gx = 0, .gy = 0, .gz = 1, .wz = 0, .valid = true};
    bool keys[SDL_NUM_SCANCODES] = {0};
    bool touching = false;
    float touch_x = 0, touch_y = 0;

    bool boot_down = false;
    bool boot_listen = false;
    uint32_t boot_t0 = 0;
    bool pwr_down = false;
    bool pwr_held = false;
    uint32_t pwr_t0 = 0;

    float t = 0.0f;
    float dt = 1.0f / fps;
    int frame = 0;
    int running = 1;
    uint32_t start_ms = headless ? 0 : SDL_GetTicks();

    while (running) {
        uint32_t now = headless ? (uint32_t)(frame * (1000.0f / fps)) : SDL_GetTicks();
        if (!headless) {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) running = 0;
                else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    keys[ev.key.keysym.scancode] = true;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE) running = 0;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_B && !boot_down) {
                        boot_down = true;
                        boot_listen = false;
                        boot_t0 = now;
                        if (cfg->boot_mode == WV_BOOT_DOWN_UP)
                            emit(cfg, WV_BOOT_DOWN, 0, 0);
                    }
                    if (ev.key.keysym.scancode == SDL_SCANCODE_P && !pwr_down) {
                        pwr_down = true;
                        pwr_held = false;
                        pwr_t0 = now;
                    }
                } else if (ev.type == SDL_KEYUP) {
                    keys[ev.key.keysym.scancode] = false;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_B && boot_down) {
                        uint32_t held = now - boot_t0;
                        if (cfg->boot_mode == WV_BOOT_CHOMP) {
                            if (boot_listen) {
                                emit(cfg, WV_LISTEN_END, 1, 0);
                            } else if ((int)held < boot_tap_ms) {
                                emit(cfg, WV_BOOT_TAP, 0, 0);
                            }
                        } else {
                            emit(cfg, WV_BOOT_UP, 0, 0);
                        }
                        boot_down = false;
                        boot_listen = false;
                    }
                    if (ev.key.keysym.scancode == SDL_SCANCODE_P && pwr_down) {
                        if (!pwr_held) emit(cfg, WV_PWR_TAP, 0, 0);
                        pwr_down = false;
                        pwr_held = false;
                    }
                } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    map_mouse(cfg, ev.button.x, ev.button.y, pad, &touch_x, &touch_y);
                    touching = true;
                    emit(cfg, WV_TOUCH_DOWN, touch_x, touch_y);
                } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                    map_mouse(cfg, ev.button.x, ev.button.y, pad, &touch_x, &touch_y);
                    if (touching) emit(cfg, WV_TOUCH_UP, touch_x, touch_y);
                    touching = false;
                } else if (ev.type == SDL_MOUSEMOTION && touching) {
                    map_mouse(cfg, ev.motion.x, ev.motion.y, pad, &touch_x, &touch_y);
                    emit(cfg, WV_TOUCH_MOVE, touch_x, touch_y);
                }
            }

            /* Hold thresholds while keys are down */
            if (boot_down && cfg->boot_mode == WV_BOOT_CHOMP && !boot_listen) {
                if ((int)(now - boot_t0) >= boot_hold_ms) {
                    boot_listen = true;
                    emit(cfg, WV_LISTEN_START, 0, 0);
                }
            }
            if (pwr_down && !pwr_held && (int)(now - pwr_t0) >= pwr_hold_ms) {
                pwr_held = true;
                emit(cfg, WV_PWR_HOLD, 0, 0);
            }

            /* Tilt from WASD / arrows */
            float tx = 0, ty = 0;
            if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) tx -= 1;
            if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) tx += 1;
            if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) ty -= 1;
            if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) ty += 1;
            if (tx != 0 || ty != 0) {
                float len = sqrtf(tx * tx + ty * ty);
                tx /= len; ty /= len;
                float tilt = 0.55f;
                motion.gx = tx * tilt;
                motion.gy = ty * tilt;
                float gxy2 = motion.gx * motion.gx + motion.gy * motion.gy;
                motion.gz = sqrtf(fmaxf(0.0f, 1.0f - gxy2));
            } else {
                motion.gx = 0; motion.gy = 0; motion.gz = 1;
            }
            motion.valid = true;
        }

        if (cfg->tick) cfg->tick(cfg->userdata, t, dt, &motion);
        cfg->render_rgb(cfg->userdata, rgb);

        if (flat) {
            scale_blit_flat(pix, ww, wh, rgb, cfg->lw, cfg->lh, scale, view_cx, view_cy, view_r);
        } else {
            compose_device_frame(pix, ww, wh, rgb, cfg->lw, cfg->lh, scale,
                                pad, view_cx, view_cy, view_r, safe_r);
        }

        if (!headless) {
            SDL_UpdateTexture(tex, NULL, pix, ww * 4);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren);
        }

        frame++;
        t += dt;
        if (frames_limit > 0 && frame >= frames_limit) running = 0;

        if (!headless) {
            uint32_t target = start_ms + (uint32_t)(frame * (1000.0f / fps));
            uint32_t cur = SDL_GetTicks();
            if (target > cur) SDL_Delay(target - cur);
        }
    }

    if (shot) {
        argb_to_rgb(shot_rgb, pix, ww, wh);
        if (wv_png_write(shot, shot_rgb, ww, wh) == 0)
            printf("wrote %s (%dx%d)%s\n", shot, ww, wh, flat ? "" : " [device frame]");
        else
            fprintf(stderr, "failed to write %s\n", shot);
    }

    free(rgb);
    free(pix);
    free(shot_rgb);
    if (!headless) {
        if (tex) SDL_DestroyTexture(tex);
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        SDL_Quit();
    }
    return 0;
}

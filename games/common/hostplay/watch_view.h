// Shared SDL2 playable watch window for Retro Cartridge host sims.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WV_TOUCH_DOWN = 0,
    WV_TOUCH_MOVE,
    WV_TOUCH_UP,
    WV_BOOT_DOWN,
    WV_BOOT_UP,
    WV_BOOT_TAP,
    WV_LISTEN_START,
    WV_LISTEN_END,
    WV_PWR_TAP,
    WV_PWR_HOLD,
} wv_ev_type_t;

typedef enum {
    WV_BOOT_DOWN_UP = 0, /* B press/release -> BOOT_DOWN / BOOT_UP (most games) */
    WV_BOOT_CHOMP,       /* short B -> BOOT_TAP; hold -> LISTEN_START / LISTEN_END */
} wv_boot_mode_t;

typedef struct {
    wv_ev_type_t type;
    float        x, y; /* logical pixels */
} wv_ev_t;

typedef struct {
    float gx, gy, gz; /* gravity: +x right, +y down, +z toward viewer */
    float wz;
    bool  valid;
} wv_motion_t;

typedef struct watch_view_cfg {
    const char *title;
    int         lw, lh;                 /* logical framebuffer size */
    int         scale;                  /* FB scale; window adds a device bezel around it */
    int         view_cx, view_cy;       /* circular glass center (logical) */
    int         view_r;                 /* circular glass / clip radius (logical) */
    int         safe_r;                 /* optional UI-safe radius; 0 = auto (155p -> 72) */
    float       fps;                    /* target frame rate */
    wv_boot_mode_t boot_mode;
    int         boot_tap_ms;            /* Chomp: short press threshold (default 155) */
    int         boot_hold_ms;           /* Chomp: listen engage (default 160) */
    int         pwr_hold_ms;            /* PWR hold threshold (default 1500) */

    void (*init)(void *ud);
    void (*tick)(void *ud, float t, float dt, const wv_motion_t *m);
    /* Fill rgb with lw*lh packed RGB888 pixels (row-major). */
    void (*render_rgb)(void *ud, uint8_t *rgb);
    void (*on_event)(void *ud, const wv_ev_t *e);
    void *userdata;
} watch_view_cfg_t;

/** Expand 8-bit indexed frame + RGB565 palette into packed RGB888. */
void wv_rgb_from_palette8(uint8_t *rgb, const uint8_t *idx, int lw, int lh, int idx_stride,
                          const uint16_t *palette, int pal_count);

/** Expand little-endian RGB565 frame into packed RGB888. */
void wv_rgb_from_rgb565(uint8_t *rgb, const uint16_t *src, int lw, int lh, int src_stride);

/** Write a packed RGB888 image as an uncompressed PNG. Returns 0 on success. */
int wv_png_write(const char *path, const uint8_t *rgb, int w, int h);

/**
 * Run the interactive watch window with a Waveshare-style circular AMOLED frame.
 * Pixels outside the glass stay visible but dimmed so crop is obvious.
 * CLI: [--frames N] [--shot path.png] [--fps F] [--flat]
 *   --flat  square FB only (no bezel / crop dim)
 * Returns 0 on success, non-zero on error.
 */
int watch_view_run(const watch_view_cfg_t *cfg, int argc, char **argv);

#ifdef __cplusplus
}
#endif

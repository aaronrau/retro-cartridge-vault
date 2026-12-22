// Playable SDL2 host for Pocket Watch.
#include "watch_view.h"
#include "game.h"
#include <string.h>
#include <stdio.h>

static uint16_t s_fb[LW * LH];
static uint16_t s_zbuf[BAND_H][LW];

static void on_init(void *ud)
{
    (void)ud;
    game_init();
}

static void on_tick(void *ud, float t, float dt, const wv_motion_t *m)
{
    (void)ud;
    game_motion_t gm = {.gz = 1, .valid = true};
    if (m) {
        gm.gx = m->gx; gm.gy = m->gy; gm.gz = m->gz;
        gm.wx = 0; gm.wy = 0; gm.wz = m->wz;
        gm.valid = m->valid;
    }
    game_tick(t, dt, &gm);
}

static void on_render(void *ud, uint8_t *rgb)
{
    (void)ud;
    memset(s_fb, 0, sizeof(s_fb));
    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        int y0 = ty * BAND_H;
        int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
        band_t B = {s_fb + y0 * LW, y0, y1};
        game_draw_z(&B, s_zbuf);
    }
    wv_rgb_from_rgb565(rgb, s_fb, LW, LH, LW);
}

static void on_event(void *ud, const wv_ev_t *e)
{
    (void)ud;
    game_ev_t ge = {0};
    switch (e->type) {
    case WV_TOUCH_DOWN: ge.type = EV_TOUCH_DOWN; ge.x = e->x; ge.y = e->y; break;
    case WV_TOUCH_MOVE: ge.type = EV_TOUCH_MOVE; ge.x = e->x; ge.y = e->y; break;
    case WV_TOUCH_UP:   ge.type = EV_TOUCH_UP;   ge.x = e->x; ge.y = e->y; break;
    case WV_BOOT_DOWN:  ge.type = EV_BOOT_DOWN; break;
    case WV_BOOT_UP:    ge.type = EV_BOOT_UP; break;
    case WV_PWR_TAP:    ge.type = EV_PWR_TAP; break;
    case WV_PWR_HOLD:   ge.type = EV_PWR_HOLD; break;
    default: return;
    }
    game_post(&ge);
}

int main(int argc, char **argv)
{
    watch_view_cfg_t cfg = {
        .title = "Pocket Watch",
        .lw = LW, .lh = LH, .scale = 1,
        .view_cx = VIEW_CX, .view_cy = VIEW_CY, .view_r = VIEW_R,
        .fps = 30.0f,
        .boot_mode = WV_BOOT_DOWN_UP,
        .init = on_init,
        .tick = on_tick,
        .render_rgb = on_render,
        .on_event = on_event,
    };
    return watch_view_run(&cfg, argc, argv);
}

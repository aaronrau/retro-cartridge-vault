// Playable SDL2 host for Chomp.
#include "watch_view.h"
#include "game.h"
#include "gfx.h"
#include "host.h"
#include <string.h>
#include <stdio.h>

static uint8_t s_fb[LH * LW];

static void on_init(void *ud)
{
    (void)ud;
    gfx_init();
    game_init();
}

static void on_tick(void *ud, float t, float dt, const wv_motion_t *m)
{
    (void)ud;
    sim_t = t;
    game_motion_t gm = {.gz = 1, .valid = true};
    if (m) {
        gm.gx = m->gx; gm.gy = m->gy; gm.gz = m->gz; gm.wz = m->wz;
        gm.valid = m->valid;
    }
    game_tick(t, dt, &gm);
}

static void on_render(void *ud, uint8_t *rgb)
{
    (void)ud;
    uint8_t band[LWP * TILE];
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        game_draw(&B);
        for (int y = y0; y < y1; y++) memcpy(s_fb + y * LW, band + (y - y0) * LWP, LW);
    }
    wv_rgb_from_palette8(rgb, s_fb, LW, LH, LW, gfx_palette, C_COUNT);
}

static void on_event(void *ud, const wv_ev_t *e)
{
    (void)ud;
    game_ev_t ge = {0};
    switch (e->type) {
    case WV_TOUCH_DOWN: ge.type = EV_TOUCH_DOWN; ge.x = e->x; ge.y = e->y; break;
    case WV_TOUCH_MOVE: ge.type = EV_TOUCH_MOVE; ge.x = e->x; ge.y = e->y; break;
    case WV_TOUCH_UP:   ge.type = EV_TOUCH_UP;   ge.x = e->x; ge.y = e->y; break;
    case WV_BOOT_TAP:   ge.type = EV_BOOT_TAP; break;
    case WV_LISTEN_START: ge.type = EV_LISTEN_START; ge.a = 0; break;
    case WV_LISTEN_END:
        ge.type = EV_LISTEN_END; ge.a = 1;
        game_post(&ge);
        ge.type = EV_SPEECH; ge.a = -1; ge.b = 400; ge.x = -20;
        game_post(&ge);
        return;
    case WV_PWR_TAP:  ge.type = EV_PWR_TAP; break;
    case WV_PWR_HOLD: ge.type = EV_PWR_HOLD; break;
    default: return;
    }
    game_post(&ge);
}

int main(int argc, char **argv)
{
    watch_view_cfg_t cfg = {
        .title = "Chomp",
        .lw = LW, .lh = LH, .scale = 3,
        .view_cx = LC, .view_cy = LC, .view_r = JAR_R,
        .fps = 30.0f,
        .boot_mode = WV_BOOT_CHOMP,
        .boot_tap_ms = 155,
        .boot_hold_ms = 160,
        .init = on_init,
        .tick = on_tick,
        .render_rgb = on_render,
        .on_event = on_event,
    };
    return watch_view_run(&cfg, argc, argv);
}

// Playable SDL2 host for HD-2D Pixel Park Cartridge Library OS (232x232 RGB565).
#include "watch_view.h"
#include "lib.h"
#include "gfx.h"
#include "park_link.h"
#include <string.h>
#include <stdio.h>

double host_t = 0.0;
extern void host_reset_avatar(bool registered);

static uint16_t s_fb[LH * LW];

static void seed_mock_catalog(void)
{
    lib_game_t g[5];
    memset(g, 0, sizeof(g));

    snprintf(g[0].id, sizeof(g[0].id), "monvale");
    snprintf(g[0].name, sizeof(g[0].name), "MONSTER VALE");
    snprintf(g[0].genre, sizeof(g[0].genre), "RPG 1-2P BLE");
    snprintf(g[0].ver, sizeof(g[0].ver), "2.4.0");
    g[0].size = 787968; g[0].shell = 0; g[0].icon = 0;
    snprintf(g[0].notes[0], 26, "64 BIT-PACKED MONS");
    g[0].note_n = 1;

    snprintf(g[1].id, sizeof(g[1].id), "minigp");
    snprintf(g[1].name, sizeof(g[1].name), "MINI GP");
    snprintf(g[1].genre, sizeof(g[1].genre), "RACER 1-2P BLE");
    snprintf(g[1].ver, sizeof(g[1].ver), "1.2.0");
    g[1].size = 747088; g[1].shell = 1; g[1].icon = 1;
    g[1].note_n = 0;

    snprintf(g[2].id, sizeof(g[2].id), "ringroad");
    snprintf(g[2].name, sizeof(g[2].name), "RING ROAD");
    snprintf(g[2].genre, sizeof(g[2].genre), "CITY 1-2P BLE");
    snprintf(g[2].ver, sizeof(g[2].ver), "1.5.0");
    g[2].size = 757280; g[2].shell = 2; g[2].icon = 2;
    g[2].note_n = 0;

    snprintf(g[3].id, sizeof(g[3].id), "lamplight");
    snprintf(g[3].name, sizeof(g[3].name), "LAMPLIGHT");
    snprintf(g[3].genre, sizeof(g[3].genre), "JRPG 1-2P BLE");
    snprintf(g[3].ver, sizeof(g[3].ver), "2.0.0");
    g[3].size = 776544; g[3].shell = 3; g[3].icon = 3;
    g[3].note_n = 0;

    snprintf(g[4].id, sizeof(g[4].id), "chomp");
    snprintf(g[4].name, sizeof(g[4].name), "CHOMP PET");
    snprintf(g[4].genre, sizeof(g[4].genre), "PET 1P VOICE");
    snprintf(g[4].ver, sizeof(g[4].ver), "2.1.0");
    g[4].size = 758880; g[4].shell = 4; g[4].icon = 4;
    g[4].note_n = 0;

    lib_slot_t sl = {.valid = true, .slot = 0};
    snprintf(sl.id, sizeof(sl.id), "monvale");
    snprintf(sl.ver, sizeof(sl.ver), "2.4.0");
    lib_on_slot(&sl);

    lib_net_status_t st = {0};
    st.wifi = WIFI_CONNECTED;
    st.synced = true;
    snprintf(st.ssid, sizeof(st.ssid), "HOME-WIFI");
    snprintf(st.ip, sizeof(st.ip), "192.168.1.99");
    snprintf(st.server_url, sizeof(st.server_url), "http://192.168.1.100:8088");
    lib_on_net_status(&st);
    lib_on_catalog(g, 5);
}

static void on_init(void *ud)
{
    (void)ud;
    host_reset_avatar(false);
    lib_init();
    seed_mock_catalog();
    uint32_t pub_ip = 0;
    cart_ipv4_parse("203.0.113.77", &pub_ip);
    lib_on_park_transport_ready(true, true, true, pub_ip);
}

static void on_tick(void *ud, float t, float dt, const wv_motion_t *m)
{
    (void)ud;
    host_t = t;
    if (m && m->valid) {
        lib_motion_t lm = {
            .gx = m->gx, .gy = m->gy, .gz = m->gz,
            .wx = 0.0f, .wy = 0.0f, .wz = m->wz * (180.0f / 3.14159265f),
            .valid = true,
        };
        lib_on_motion(&lm);
    }
    lib_tick(t, dt);
}

static void on_render(void *ud, uint8_t *rgb)
{
    (void)ud;
    uint16_t band[LWP * TILE];
    lib_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        lib_draw(&B);
        for (int y = y0; y < y1; y++) memcpy(s_fb + y * LW, band + (y - y0) * LWP, LW * sizeof(uint16_t));
    }
    for (int i = 0; i < LW * LH; i++) {
        uint16_t c = s_fb[i];
        rgb[i * 3 + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
        rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
    }
}

static void on_event(void *ud, const wv_ev_t *e)
{
    (void)ud;
    lib_ev_t le = {0};
    switch (e->type) {
    case WV_TOUCH_DOWN: le.type = EV_TOUCH_DOWN; le.x = e->x; le.y = e->y; break;
    case WV_TOUCH_MOVE: le.type = EV_TOUCH_MOVE; le.x = e->x; le.y = e->y; break;
    case WV_TOUCH_UP:   le.type = EV_TOUCH_UP;   le.x = e->x; le.y = e->y; break;
    case WV_BOOT_DOWN:  le.type = EV_BOOT_DOWN; break;
    case WV_BOOT_UP:    le.type = EV_BOOT_UP; break;
    case WV_PWR_TAP:    le.type = EV_PWR_TAP; break;
    case WV_PWR_HOLD:   le.type = EV_PWR_HOLD; break;
    default: return;
    }
    lib_post(&le);
}

int main(int argc, char **argv)
{
    watch_view_cfg_t cfg = {
        .title = "Pixel Park HD-2D Library OS",
        .lw = LW, .lh = LH, .scale = 2,
        .view_cx = LC, .view_cy = LC, .view_r = VIEW_R,
        .fps = 30.0f,
        .boot_mode = WV_BOOT_DOWN_UP,
        .init = on_init,
        .tick = on_tick,
        .render_rgb = on_render,
        .on_event = on_event,
    };
    return watch_view_run(&cfg, argc, argv);
}

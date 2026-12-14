// Night Heist Bluetooth LE 2-Player Co-Op Heist sync protocol.
#include "game_int.h"

#include <string.h>

extern void play_peer_interact(int idx);

#define PKT_STATE    0x01
#define PKT_INTERACT 0x02

typedef struct __attribute__((packed)) {
    uint8_t  type;
    uint8_t  level;
    int16_t  x10, y10;
    int8_t   dir10;
    uint8_t  state;
    uint8_t  loot;
} pkt_state_t;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t level;
    uint8_t prop_idx;
} pkt_interact_t;

void mp_set_mode(int cmd)
{
    if (cmd == 0) plat_mp_stop();
    else if (cmd == 1) plat_mp_auto();
    else if (cmd == 2) plat_mp_start(true);
    else if (cmd == 3) plat_mp_start(false);
}

const char *mp_state_str(void)
{
    switch (G.mp.state) {
    case PLAT_MP_AUTO:       return "AUTO";
    case PLAT_MP_HOSTING:    return "HOST";
    case PLAT_MP_SCANNING:   return "SCAN";
    case PLAT_MP_CONNECTING: return "LINK..";
    case PLAT_MP_LINKED:     return G.mp.is_host ? "P1 OK" : "P2 OK";
    default:                 return "OFF";
    }
}

void mp_send_interact(int prop_idx)
{
    if (!G.mp.linked || prop_idx < 0 || prop_idx >= MAX_PROPS) return;
    pkt_interact_t p = {PKT_INTERACT, (uint8_t)G.level, (uint8_t)prop_idx};
    plat_mp_send(&p, sizeof(p));
}

void mp_tick(float dt)
{
    G.mp.state = plat_mp_state();
    G.mp.linked = (G.mp.state == PLAT_MP_LINKED);
    G.mp.is_host = plat_mp_is_host();
    G.mp.rssi = (int8_t)plat_mp_rssi();
    if (!G.mp.linked) {
        G.mp.peer_valid = false;
        return;
    }

    G.mp.tx_t += dt;
    if (G.mp.tx_t >= 0.08f && G.mode == MODE_PLAY) {
        G.mp.tx_t = 0;
        pkt_state_t p = {
            .type   = PKT_STATE,
            .level  = (uint8_t)G.level,
            .x10    = (int16_t)(G.px * 10.0f),
            .y10    = (int16_t)(G.py * 10.0f),
            .dir10  = (int8_t)(G.pdir * 20.0f),
            .state  = (uint8_t)(G.pick_prop >= 0 ? 2 : G.hidden ? 3 : (G.vx != 0 || G.vy != 0) ? 1 : 0),
            .loot   = (uint8_t)(G.loot_count + (G.has_target ? 1 : 0)),
        };
        plat_mp_send(&p, sizeof(p));
    }

    uint8_t buf[20];
    size_t len;
    while ((len = plat_mp_recv(buf, sizeof(buf))) > 0) {
        if (buf[0] == PKT_STATE && len >= sizeof(pkt_state_t)) {
            pkt_state_t p;
            memcpy(&p, buf, sizeof(p));
            G.mp.plevel = p.level;
            G.mp.px = (float)p.x10 * 0.1f;
            G.mp.py = (float)p.y10 * 0.1f;
            G.mp.pdir = (float)p.dir10 * 0.05f;
            G.mp.pstate = p.state;
            G.mp.ploot = p.loot;
            G.mp.peer_valid = true;
            G.mp.rx_age = 0;
        } else if (buf[0] == PKT_INTERACT && len >= sizeof(pkt_interact_t)) {
            pkt_interact_t p;
            memcpy(&p, buf, sizeof(p));
            if (p.level == (uint8_t)G.level && G.mode == MODE_PLAY) {
                play_peer_interact(p.prop_idx);
            }
        }
    }

    if (G.mp.peer_valid) {
        G.mp.rx_age += dt;
        if (G.mp.rx_age > 2.5f) G.mp.peer_valid = false;
    }
}

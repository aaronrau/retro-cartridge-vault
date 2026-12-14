// Isekai Hero! Bluetooth LE 2-Player Co-Op Comedy sync (P1 Hero Kenji + P2 Goddess Lumi!).
#include "game_int.h"

#include <string.h>

#define PKT_STATE 0x01
#define PKT_HIT   0x02

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t ep;
    uint8_t phase;
    uint8_t combo;
} pkt_state_t;

typedef struct __attribute__((packed)) {
    uint8_t type;
    uint8_t ep;
    uint8_t beat;
} pkt_hit_t;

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

void mp_send_hit(uint8_t ep, uint8_t beat)
{
    if (!G.mp.linked) return;
    pkt_hit_t p = {PKT_HIT, ep, beat};
    plat_mp_send(&p, sizeof(p));
}

void mp_tick(float dt)
{
    G.mp.state = plat_mp_state();
    G.mp.linked = (G.mp.state == PLAT_MP_LINKED);
    G.mp.is_host = plat_mp_is_host();
    G.mp.rssi = (int8_t)plat_mp_rssi();
    if (!G.mp.linked) { G.mp.peer_valid = false; return; }

    G.mp.tx_t += dt;
    if (G.mp.tx_t >= 0.15f) {
        G.mp.tx_t = 0;
        pkt_state_t p = {PKT_STATE, (uint8_t)G.ep, (uint8_t)G.phase, (uint8_t)(G.combo > 255 ? 255 : G.combo)};
        plat_mp_send(&p, sizeof(p));
    }

    uint8_t buf[20];
    size_t len;
    while ((len = plat_mp_recv(buf, sizeof(buf))) > 0) {
        if (buf[0] == PKT_STATE && len >= sizeof(pkt_state_t)) {
            pkt_state_t p;
            memcpy(&p, buf, sizeof(p));
            G.mp.pep = p.ep;
            G.mp.pphase = p.phase;
            G.mp.pcombo = p.combo;
            G.mp.peer_valid = true;
            G.mp.rx_age = 0;
        } else if (buf[0] == PKT_HIT && len >= sizeof(pkt_hit_t)) {
            pkt_hit_t p;
            memcpy(&p, buf, sizeof(p));
            G.mp.plast_ok = 1;
            play_peer_hit(p.ep, p.beat);
        }
    }

    if (G.mp.peer_valid) {
        G.mp.rx_age += dt;
        if (G.mp.rx_age > 3.0f) G.mp.peer_valid = false;
    }
}

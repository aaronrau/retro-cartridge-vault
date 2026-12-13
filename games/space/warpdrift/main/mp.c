// Warp Drift 2P BLE synchronization (Co-Op Campaign & 1v1 Gravity-Well Duel).
#include "game_int.h"

#include <string.h>

enum {
    PKT_HELLO      = 1,
    PKT_START      = 2,
    PKT_STATE      = 3,
    PKT_HIT        = 4,
    PKT_SPEC       = 5,
    PKT_DUEL_SCORE = 6,
};

static void wr_i16(uint8_t *p, int16_t v)  { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); }
static int16_t rd_i16(const uint8_t *p)    { return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void mp_start(int role)
{
    W.mp_tx_t = 0.0f;
    plat_mp_start(role);
}

void mp_stop(void)
{
    plat_mp_stop();
    W.mp_active = false;
    W.mp_is_host = false;
    W.p[1].active = false;
}

void mp_send_hello(void)
{
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_HELLO;
    pkt[1] = W.p[0].ship;
    pkt[2] = W.mp_want_duel ? 1 : 0;
    plat_mp_send(pkt, sizeof(pkt));
}

void mp_send_start(bool duel, int sector, int bcn, uint32_t seed)
{
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_START;
    pkt[1] = duel ? 1 : 0;
    pkt[2] = (uint8_t)sector;
    pkt[3] = (uint8_t)bcn;
    pkt[4] = W.p[0].ship;
    wr_u32(&pkt[5], seed);
    plat_mp_send(pkt, sizeof(pkt));
}

void mp_send_hit(uint8_t target_type, uint8_t idx, int dmg, bool pierce_shd, bool ion)
{
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_HIT;
    pkt[1] = target_type;
    pkt[2] = idx;
    pkt[3] = (uint8_t)(dmg > 255 ? 255 : dmg);
    pkt[4] = (uint8_t)((pierce_shd ? 1 : 0) | (ion ? 2 : 0));
    plat_mp_send(pkt, sizeof(pkt));
}

void mp_send_spec(uint8_t ship_id, float x, float y)
{
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_SPEC;
    pkt[1] = ship_id;
    wr_i16(&pkt[2], (int16_t)(x * 16.0f));
    wr_i16(&pkt[4], (int16_t)(y * 16.0f));
    plat_mp_send(pkt, sizeof(pkt));
}

void mp_send_duel_score(int s0, int s1)
{
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_DUEL_SCORE;
    pkt[1] = (uint8_t)s0;
    pkt[2] = (uint8_t)s1;
    plat_mp_send(pkt, sizeof(pkt));
}

static void mp_send_state(void)
{
    const craft_t *c = &W.p[0];
    uint8_t pkt[20] = {0};
    pkt[0] = PKT_STATE;
    pkt[1] = c->ship;
    pkt[2] = c->pwr;
    pkt[3] = (uint8_t)((c->alive ? 1 : 0) | (c->thrusting ? 2 : 0) | (c->cloak_t > 0.0f ? 4 : 0));
    wr_i16(&pkt[4],  (int16_t)(c->x * 16.0f));
    wr_i16(&pkt[6],  (int16_t)(c->y * 16.0f));
    wr_i16(&pkt[8],  (int16_t)(c->vx * 16.0f));
    wr_i16(&pkt[10], (int16_t)(c->vy * 16.0f));
    wr_i16(&pkt[12], (int16_t)(c->ang * 1000.0f));
    pkt[14] = (uint8_t)(c->hull > 255 ? 255 : c->hull);
    pkt[15] = (uint8_t)c->shields;
    plat_mp_send(pkt, sizeof(pkt));
}

void mp_tick(float dt)
{
    plat_mp_state_t st = plat_mp_state();
    bool was = W.mp_active;
    W.mp_active = (st == PLAT_MP_CONNECTED);
    W.mp_is_host = plat_mp_is_host();

    if (W.mp_active && !was) {
        wd_sfx(SFX_UI_CLICK);
        wd_banner("2P LINKED!", W.mp_is_host ? "HOST: PICK MODE" : "WAIT FOR HOST", P_GREEN, 2.0f);
        mp_send_hello();
    } else if (!W.mp_active && was) {
        W.p[1].active = false;
        wd_banner("2P LINK LOST", "SOLO FLIGHT RESUMED", P_RED, 2.0f);
    }

    if (!W.mp_active) return;

    uint8_t buf[24];
    for (int n = 0; n < 8; n++) {
        size_t len = plat_mp_recv(buf, sizeof(buf));
        if (len < 4) break;
        switch (buf[0]) {
        case PKT_HELLO:
            W.mp_peer_ship = buf[1] < SHIP_COUNT ? buf[1] : SHIP_VANGUARD;
            W.mp_want_duel = (buf[2] != 0);
            break;
        case PKT_START: {
            bool duel = (buf[1] != 0);
            int sec   = buf[2] < MAX_SECTORS ? buf[2] : 0;
            int bcn   = buf[3] < MAX_BEACONS ? buf[3] : 1;
            W.mp_peer_ship = buf[4] < SHIP_COUNT ? buf[4] : SHIP_VANGUARD;
            W.rng = rd_u32(&buf[5]);
            if (duel) {
                play_start_duel((uint8_t)W.ui_ship);
            } else {
                play_start_campaign((uint8_t)W.ui_ship);
                if (sec != W.sector) sector_generate(sec);
                sector_enter_beacon(bcn);
            }
            break;
        }
        case PKT_STATE: {
            craft_t *r = &W.p[1];
            r->active    = true;
            r->ship      = buf[1] < SHIP_COUNT ? buf[1] : SHIP_VANGUARD;
            r->pwr       = buf[2] < PWR_COUNT ? buf[2] : PWR_WEP;
            r->alive     = (buf[3] & 1) != 0;
            r->thrusting = (buf[3] & 2) != 0;
            r->cloak_t   = (buf[3] & 4) ? 0.4f : 0.0f;
            r->x         = (float)rd_i16(&buf[4]) / 16.0f;
            r->y         = (float)rd_i16(&buf[6]) / 16.0f;
            r->vx        = (float)rd_i16(&buf[8]) / 16.0f;
            r->vy        = (float)rd_i16(&buf[10]) / 16.0f;
            r->ang       = (float)rd_i16(&buf[12]) / 1000.0f;
            r->hull      = buf[14];
            r->shields   = buf[15];
            break;
        }
        case PKT_HIT:
            play_apply_remote_hit(buf[1], buf[2], buf[3], (buf[4] & 1) != 0, (buf[4] & 2) != 0);
            break;
        case PKT_SPEC:
            play_apply_remote_spec(buf[1], (float)rd_i16(&buf[2]) / 16.0f, (float)rd_i16(&buf[4]) / 16.0f);
            break;
        case PKT_DUEL_SCORE:
            /* Mirror host score from client perspective */
            W.duel_score[0] = buf[2];
            W.duel_score[1] = buf[1];
            break;
        default:
            break;
        }
    }

    W.mp_tx_t += dt;
    if (W.mode == MODE_PLAY && W.mp_tx_t >= 0.05f) {
        W.mp_tx_t = 0.0f;
        mp_send_state();
    }
}

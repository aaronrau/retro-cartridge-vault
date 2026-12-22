// BOMB BLITZ — 2P Wireless BLE Watch-to-Watch Synchronization Protocol (VS & Co-Op).
#include "game_int.h"

#include <string.h>

enum {
    PKT_STATE     = 1, /* 14 B coalesced bomber pose + stats */
    PKT_START     = 2, /* 9 B  Host -> Guest match launch (seed, mode, theme, duel, round) */
    PKT_ROUND     = 3, /* 7 B  Host -> Guest next round/stage launch */
    PKT_BOMB      = 4, /* 5 B  Bomber planted a bomb at (gx, gy) */
    PKT_KICK      = 5, /* 5 B  Bomber kicked a bomb at (gx, gy) in dir (dx, dy) */
    PKT_PICKUP    = 6, /* 5 B  Bomber picked up a power-up at (gx, gy) */
    PKT_KILL      = 7, /* 3 B  Bomber KO event */
    PKT_ROUND_END = 8, /* 6 B  Host authoritative round result & crown counts */
    PKT_MOB_KILL  = 9, /* 2 B  Co-Op monster defeated */
};

static inline void wr16(uint8_t *p, int16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static inline int16_t rd16(const uint8_t *p)
{
    return (int16_t)(p[0] | (p[1] << 8));
}

static inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static inline uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void mp_start_auto(void)
{
    G.mp_active = true;
    G.mp_peer_ready = false;
    G.mp_rx_age = 0;
    G.mp_tx_acc = 0;
    plat_mp_start(0);
}

void mp_start_role(bool host)
{
    G.mp_active = true;
    G.mp_peer_ready = false;
    G.mp_rx_age = 0;
    G.mp_tx_acc = 0;
    plat_mp_start(host ? 1 : 2);
}

void mp_stop(void)
{
    plat_mp_stop();
    G.mp_active = false;
    G.mp_is_host = false;
    G.mp_peer_ready = false;
    G.mp_state = PLAT_MP_OFF;
}

void mp_send_start(uint32_t seed)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[9];
    b[0] = PKT_START;
    wr32(b + 1, seed);
    b[5] = (uint8_t)G.mode;
    b[6] = G.theme;
    b[7] = G.save.duel_1v1;
    b[8] = G.round_num;
    plat_mp_send(b, sizeof(b));
}

void mp_send_round(uint32_t seed)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[7];
    b[0] = PKT_ROUND;
    wr32(b + 1, seed);
    b[5] = G.round_num;
    b[6] = G.theme;
    plat_mp_send(b, sizeof(b));
}

void mp_send_bomb(uint8_t bidx, uint8_t gx, uint8_t gy, uint8_t fire)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[5] = {PKT_BOMB, bidx, gx, gy, fire};
    plat_mp_send(b, sizeof(b));
}

void mp_send_kick(uint8_t gx, uint8_t gy, int8_t dx, int8_t dy)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[5] = {PKT_KICK, gx, gy, (uint8_t)dx, (uint8_t)dy};
    plat_mp_send(b, sizeof(b));
}

void mp_send_pickup(uint8_t bidx, uint8_t gx, uint8_t gy, uint8_t kind)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[5] = {PKT_PICKUP, bidx, gx, gy, kind};
    plat_mp_send(b, sizeof(b));
}

void mp_send_kill(uint8_t victim, int8_t killer)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[3] = {PKT_KILL, victim, (uint8_t)killer};
    plat_mp_send(b, sizeof(b));
}

void mp_send_round_end(int8_t winner)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[6];
    b[0] = PKT_ROUND_END;
    b[1] = (uint8_t)winner;
    for (int i = 0; i < MAX_BOMBERS; i++) b[2 + i] = G.b[i].wins;
    plat_mp_send(b, sizeof(b));
}

void mp_send_mob_kill(uint8_t midx)
{
    if (!G.mp_active || G.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[2] = {PKT_MOB_KILL, midx};
    plat_mp_send(b, sizeof(b));
}

static void send_bomber_state(uint8_t bidx)
{
    if (bidx >= MAX_BOMBERS || !G.b[bidx].active) return;
    const bomber_t *p = &G.b[bidx];
    uint8_t b[14];
    b[0] = PKT_STATE;
    b[1] = bidx;
    wr16(b + 2, (int16_t)(p->x * 256.0f));
    wr16(b + 4, (int16_t)(p->y * 256.0f));
    b[6] = (uint8_t)((p->dir & 3u)
                   | (p->alive ? 4u : 0u)
                   | (p->shield ? 8u : 0u)
                   | (p->kick ? 16u : 0u)
                   | (p->curse_t > 0.0f ? 32u : 0u));
    b[7] = (uint8_t)((p->max_bombs & 0x0Fu) | ((p->fire & 0x0Fu) << 4));
    b[8] = p->speed;
    b[9] = p->wins;
    wr32(b + 10, p->score);
    plat_mp_send(b, sizeof(b));
}

static void on_packet(const uint8_t *b, size_t n)
{
    if (n < 2) return;
    G.mp_rx_age = 0;
    G.mp_peer_ready = true;

    switch (b[0]) {
    case PKT_START:
        if (n >= 9 && !G.mp_is_host) {
            uint32_t seed = rd32(b + 1);
            bmode_t m = (b[5] == MODE_BLE_COOP) ? MODE_BLE_COOP : MODE_BLE_VS;
            G.theme = b[6] % THEME_COUNT;
            G.save.theme = G.theme;
            G.save.duel_1v1 = b[7] ? 1 : 0;
            G.save.ble_coop = (m == MODE_BLE_COOP) ? 1 : 0;
            draw_sync_theme_palette();
            bblz_start_match(m, seed);
            bblz_set_banner(m == MODE_BLE_COOP ? "2P CO-OP LINKED!" : "2P VS LINKED!",
                            "YOU ARE P2 RED!", 1.4f);
            plat_sfx(SFX_LINK);
        }
        break;
    case PKT_ROUND:
        if (n >= 7 && !G.mp_is_host) {
            uint32_t seed = rd32(b + 1);
            G.round_num = b[5];
            G.theme = b[6] % THEME_COUNT;
            draw_sync_theme_palette();
            bblz_start_round(seed);
        }
        break;
    case PKT_STATE:
        if (n >= 14) {
            uint8_t idx = b[1];
            if (idx < MAX_BOMBERS && idx != G.local_idx) {
                bomber_t *p = &G.b[idx];
                p->active = true;
                p->rx = (float)rd16(b + 2) / 256.0f;
                p->ry = (float)rd16(b + 4) / 256.0f;
                if (p->x < 0.5f || p->y < 0.5f) { p->x = p->rx; p->y = p->ry; }
                p->dir = b[6] & 3u;
                bool al = (b[6] & 4u) != 0;
                if (p->alive && !al) p->ko_t = 0.65f;
                p->alive = al;
                p->shield = (b[6] & 8u) != 0;
                p->kick = (b[6] & 16u) != 0;
                if ((b[6] & 32u) && p->curse_t <= 0.0f) p->curse_t = 2.0f;
                p->max_bombs = b[7] & 0x0Fu;
                p->fire = (b[7] >> 4) & 0x0Fu;
                p->speed = b[8];
                p->wins = b[9];
                p->score = rd32(b + 10);
            }
        }
        break;
    case PKT_BOMB:
        if (n >= 5 && (G.st == ST_PLAY || G.st == ST_READY)) {
            uint8_t idx = b[1];
            if (idx < MAX_BOMBERS) {
                if (b[4] >= 1 && b[4] <= 6) G.b[idx].fire = b[4];
                bblz_plant_bomb(idx, b[2], b[3], true);
            }
        }
        break;
    case PKT_KICK:
        if (n >= 5 && G.st == ST_PLAY) {
            bblz_kick_bomb(G.local_idx ^ 1, b[1], b[2], (int8_t)b[3], (int8_t)b[4], true);
        }
        break;
    case PKT_PICKUP:
        if (n >= 5 && G.st == ST_PLAY) {
            bblz_apply_pickup(b[1], b[2], b[3], b[4], true);
        }
        break;
    case PKT_KILL:
        if (n >= 3 && G.st == ST_PLAY) {
            bblz_kill_bomber(b[1], (int8_t)b[2], true);
        }
        break;
    case PKT_ROUND_END:
        if (n >= 6 && !G.mp_is_host) {
            bblz_apply_remote_round_end((int8_t)b[1], b + 2);
        }
        break;
    case PKT_MOB_KILL:
        if (n >= 2 && G.st == ST_PLAY) {
            bblz_apply_remote_mob_kill(b[1]);
        }
        break;
    }
}

void mp_tick(float dt)
{
    if (!G.mp_active) return;

    plat_mp_state_t prev = G.mp_state;
    G.mp_state = plat_mp_state();
    G.mp_is_host = plat_mp_is_host();
    G.mp_rssi = plat_mp_rssi();

    if (prev != PLAT_MP_CONNECTED && G.mp_state == PLAT_MP_CONNECTED) {
        plat_sfx(SFX_LINK);
        G.mp_rx_age = 0;
        if (G.st == ST_LOBBY && G.mp_is_host) {
            uint32_t seed = plat_rand() | 1u;
            bmode_t m = G.save.ble_coop ? MODE_BLE_COOP : MODE_BLE_VS;
            bblz_start_match(m, seed);
            mp_send_start(seed);
            bblz_set_banner(m == MODE_BLE_COOP ? "2P CO-OP LINKED!" : "2P VS LINKED!",
                            "YOU ARE P1 SNOW!", 1.4f);
        }
    }

    if (prev == PLAT_MP_CONNECTED && G.mp_state != PLAT_MP_CONNECTED) {
        if (G.st == ST_PLAY || G.st == ST_READY || G.st == ST_ROUND_END) {
            /* Graceful fallback: convert disconnected remote player to AI bot! */
            int ridx = G.local_idx ^ 1;
            G.b[ridx].is_remote = false;
            G.b[ridx].is_ai = true;
            if (G.mode == MODE_BLE_VS) G.mode = MODE_VS_1P;
            else if (G.mode == MODE_BLE_COOP) G.mode = MODE_STORY_1P;
            bblz_set_banner("PEER LEFT!", "AI TOOK OVER", 1.8f);
        }
    }

    uint8_t rx[20];
    size_t n;
    while ((n = plat_mp_recv(rx, sizeof(rx))) > 0) {
        on_packet(rx, n);
    }

    if (G.mp_state != PLAT_MP_CONNECTED) return;

    G.mp_rx_age += dt;
    G.mp_tx_acc += dt;
    if (G.mp_tx_acc >= 0.033f) {
        G.mp_tx_acc = 0;
        if (G.st == ST_PLAY || G.st == ST_READY || G.st == ST_ROUND_END) {
            send_bomber_state(G.local_idx);
            /* Host also streams AI bots 2 & 3 on alternating frames in 4P BLE VS */
            if (G.mp_is_host && G.mode == MODE_BLE_VS && !G.save.duel_1v1) {
                uint8_t bot = (uint8_t)(2 + (G.mp_bot_sync_idx & 1));
                G.mp_bot_sync_idx++;
                if (G.b[bot].active) send_bomber_state(bot);
            }
        }
    }
}

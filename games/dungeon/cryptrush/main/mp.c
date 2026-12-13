// Crypt Rush 2P BLE Co-Op synchronization protocol (20-byte compact packets).
#include "game_int.h"

#include <string.h>

enum {
    PKT_HELLO  = 1, /* class, weapon, armor */
    PKT_START  = 2, /* floor, seed */
    PKT_STATE  = 3, /* pos, facing, hp, max_hp, alive, shield, cls, wep, arm */
    PKT_TILE   = 4, /* tx, ty, new_tile */
    PKT_HIT    = 5, /* target_type, idx, dmg, killed */
    PKT_SKILL  = 6, /* cls, x, y */
    PKT_CHEST  = 7, /* shared chest unlock trigger */
    PKT_REVIVE = 8, /* revive fallen partner */
};

static inline void wr16(uint8_t *p, int16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); }
static inline int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }

void mp_start(int role)
{
    G.mp_peer_ready = false;
    G.mp_rx_age = 0;
    plat_mp_start(role);
}

void mp_stop(void)
{
    plat_mp_stop();
    G.mp_active = false;
    G.mp_peer_ready = false;
    G.p[1].active = false;
}

void mp_send_hello(void)
{
    uint8_t b[8] = {
        PKT_HELLO,
        G.p[0].cls,
        G.p[0].wep,
        G.p[0].arm,
        (uint8_t)G.floor,
        G.in_run ? 1 : 0,
        0, 0
    };
    plat_mp_send(b, sizeof(b));
}

void mp_send_start(int floor, uint32_t seed)
{
    uint8_t b[10];
    b[0] = PKT_START;
    b[1] = (uint8_t)floor;
    b[2] = (uint8_t)(seed & 0xFF);
    b[3] = (uint8_t)((seed >> 8) & 0xFF);
    b[4] = (uint8_t)((seed >> 16) & 0xFF);
    b[5] = (uint8_t)((seed >> 24) & 0xFF);
    b[6] = G.p[0].cls;
    b[7] = G.p[0].wep;
    b[8] = G.p[0].arm;
    b[9] = 0;
    plat_mp_send(b, sizeof(b));
}

void mp_send_tile(int tx, int ty, uint8_t new_tile)
{
    uint8_t b[4] = {PKT_TILE, (uint8_t)tx, (uint8_t)ty, new_tile};
    plat_mp_send(b, sizeof(b));
}

void mp_send_hit(uint8_t target_type, uint8_t idx, int dmg, bool killed)
{
    uint8_t b[6];
    b[0] = PKT_HIT;
    b[1] = target_type;
    b[2] = idx;
    wr16(b + 3, (int16_t)dmg);
    b[5] = killed ? 1 : 0;
    plat_mp_send(b, sizeof(b));
}

void mp_send_skill(uint8_t cls, float x, float y)
{
    uint8_t b[6];
    b[0] = PKT_SKILL;
    b[1] = cls;
    wr16(b + 2, (int16_t)(x * 4.0f));
    wr16(b + 4, (int16_t)(y * 4.0f));
    plat_mp_send(b, sizeof(b));
}

void mp_send_chest(bool gold_chest)
{
    uint8_t b[2] = {PKT_CHEST, gold_chest ? 1 : 0};
    plat_mp_send(b, sizeof(b));
}

void mp_send_revive(void)
{
    uint8_t b[2] = {PKT_REVIVE, 1};
    plat_mp_send(b, sizeof(b));
}

static void send_state(void)
{
    uint8_t b[16];
    b[0] = PKT_STATE;
    wr16(b + 1, (int16_t)(G.p[0].x * 4.0f));
    wr16(b + 3, (int16_t)(G.p[0].y * 4.0f));
    b[5] = (uint8_t)((int8_t)(G.p[0].fx * 100.0f));
    b[6] = (uint8_t)((int8_t)(G.p[0].fy * 100.0f));
    wr16(b + 7, (int16_t)G.p[0].hp);
    wr16(b + 9, (int16_t)G.p[0].max_hp);
    b[11] = (uint8_t)((G.p[0].alive ? 1 : 0) | (G.p[0].shield_t > 0 ? 2 : 0));
    b[12] = G.p[0].cls;
    b[13] = G.p[0].wep;
    b[14] = G.p[0].arm;
    b[15] = (uint8_t)G.keys;
    plat_mp_send(b, sizeof(b));
}

static void on_packet(const uint8_t *b, size_t n)
{
    if (n < 2) return;
    G.mp_rx_age = 0;
    switch (b[0]) {
    case PKT_HELLO:
        if (n >= 6) {
            G.mp_peer_ready = true;
            G.mp_peer_cls = b[1] < CLS_COUNT ? b[1] : 0;
            G.mp_peer_wep = b[2] < LOOT_TIERS ? b[2] : 0;
            G.mp_peer_arm = b[3] < LOOT_TIERS ? b[3] : 0;
            G.p[1].cls = G.mp_peer_cls;
            G.p[1].wep = G.mp_peer_wep;
            G.p[1].arm = G.mp_peer_arm;
            loot_apply_player_stats(&G.p[1], false);
        }
        break;
    case PKT_START:
        if (n >= 9) {
            int fl = b[1];
            uint32_t seed = (uint32_t)b[2] | ((uint32_t)b[3] << 8) | ((uint32_t)b[4] << 16) | ((uint32_t)b[5] << 24);
            G.rng = seed ? seed : 0xC4197u;
            G.mp_peer_cls = b[6] < CLS_COUNT ? b[6] : 0;
            G.mp_peer_wep = b[7] < LOOT_TIERS ? b[7] : 0;
            G.mp_peer_arm = b[8] < LOOT_TIERS ? b[8] : 0;
            play_start_run(G.sv.cls, fl);
        }
        break;
    case PKT_STATE:
        if (n >= 16) {
            G.p[1].active = true;
            G.p[1].x = (float)rd16(b + 1) * 0.25f;
            G.p[1].y = (float)rd16(b + 3) * 0.25f;
            G.p[1].fx = (float)((int8_t)b[5]) / 100.0f;
            G.p[1].fy = (float)((int8_t)b[6]) / 100.0f;
            G.p[1].hp = rd16(b + 7);
            G.p[1].max_hp = rd16(b + 9);
            G.p[1].alive = (b[11] & 1) != 0;
            G.p[1].shield_t = (b[11] & 2) ? 0.5f : 0.0f;
            G.p[1].cls = b[12] < CLS_COUNT ? b[12] : 0;
            G.p[1].wep = b[13] < LOOT_TIERS ? b[13] : 0;
            G.p[1].arm = b[14] < LOOT_TIERS ? b[14] : 0;
            if (b[15] > G.keys) G.keys = b[15];
        }
        break;
    case PKT_TILE:
        if (n >= 4) play_apply_remote_tile(b[1], b[2], b[3]);
        break;
    case PKT_HIT:
        if (n >= 6) play_apply_remote_hit(b[1], b[2], rd16(b + 3), b[5] != 0);
        break;
    case PKT_SKILL:
        if (n >= 6) play_apply_remote_skill(b[1], (float)rd16(b + 2) * 0.25f, (float)rd16(b + 4) * 0.25f);
        break;
    case PKT_CHEST:
        /* Shared Co-Op Treasure Chest! Roll class-specific weapon/armor unlock for local player too! */
        {
            uint8_t cls = 0, tier = 0;
            bool is_arm = false;
            int gld = 0;
            loot_open_chest(b[1] != 0, &cls, &is_arm, &tier, &gld);
            cr_sfx(SFX_CHEST);
            if (tier < LOOT_TIERS) {
                const char *iname = is_arm ? loot_armor(cls, tier)->name : loot_weapon(cls, tier)->name;
                cr_banner("CO-OP CHEST LOOT!", iname, is_arm ? P_CYAN : P_GOLD, 2.8f);
            } else {
                cr_banner("CO-OP CHEST!", "+GOLD SHARE!", P_GOLD, 2.2f);
            }
        }
        break;
    case PKT_REVIVE:
        if (!G.p[0].alive) {
            G.p[0].alive = true;
            G.p[0].hp = G.p[0].max_hp / 2;
            G.p[0].invuln_t = 1.5f;
            cr_sfx(SFX_REVIVE);
            play_fx_ring(G.p[0].x, G.p[0].y, 24.0f, P_GREEN, 0.4f);
            cr_banner("ALLY REVIVED YOU!", "BACK IN ACTION!", P_GREEN, 2.4f);
        }
        break;
    }
}

void mp_tick(float dt)
{
    plat_mp_state_t st = plat_mp_state();
    bool conn = (st == PLAT_MP_CONNECTED);
    if (conn && !G.mp_active) {
        G.mp_active = true;
        G.mp_is_host = plat_mp_is_host();
        G.mp_peer_ready = false;
        G.mp_rx_age = 0;
        mp_send_hello();
        cr_banner("2P CO-OP LINKED!", "PICK DIFFERENT ROLES!", P_CYAN, 2.5f);
    } else if (!conn && G.mp_active) {
        G.mp_active = false;
        G.mp_peer_ready = false;
        G.p[1].active = false;
        if (G.mode == MODE_PLAY) cr_banner("2P DISCONNECTED", "SOLO CONTINUE", P_ORANGE, 2.2f);
    }

    if (!G.mp_active) return;

    uint8_t buf[20];
    size_t len;
    while ((len = plat_mp_recv(buf, sizeof(buf))) > 0) {
        on_packet(buf, len);
    }

    G.mp_tx_t += dt;
    G.mp_rx_age += dt;
    if (G.mode == MODE_PLAY && G.mp_tx_t >= 0.05f) {
        G.mp_tx_t = 0;
        send_state();
    } else if (G.mode != MODE_PLAY && G.mp_tx_t >= 0.6f) {
        G.mp_tx_t = 0;
        mp_send_hello();
    }
}

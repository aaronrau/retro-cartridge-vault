// RETRO PING PONG — 2P Wireless BLE Real-Time Synchronization Protocol (40 Hz coalesced state/input).
#include "game_int.h"

#include <string.h>

enum {
    PKT_STATE   = 1, /* 18 B Host->Guest ball+paddle+score OR 7 B Guest->Host paddle+smash */
    PKT_START   = 2, /* Host->Guest match launch */
    PKT_REMATCH = 3, /* Either->Other rematch ready */
};

static uint8_t s_pending_sfx;
static float   s_hello_t;

static inline void wr16(uint8_t *p, int16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static inline int16_t rd16(const uint8_t *p)
{
    return (int16_t)(p[0] | (p[1] << 8));
}

void mp_note_sfx(uint8_t sfx_code)
{
    if (sfx_code > 0 && sfx_code <= SFX_COUNT) s_pending_sfx = sfx_code;
}

void mp_start_auto(void)
{
    P.mp_active = true;
    P.mp_peer_ready = false;
    P.mp_rematch_me = false;
    P.mp_rematch_peer = false;
    P.mp_rx_age = 0;
    P.mp_tx_acc = 0;
    s_pending_sfx = 0;
    s_hello_t = 0;
    plat_mp_start(0); /* automatic deterministic host/guest negotiation! */
}

void mp_stop(void)
{
    plat_mp_stop();
    P.mp_active = false;
    P.mp_is_host = false;
    P.mp_peer_ready = false;
    P.mp_state = PLAT_MP_OFF;
    s_pending_sfx = 0;
}

void mp_send_match_start(uint8_t win_pts, uint8_t theme)
{
    uint8_t b[4] = {PKT_START, win_pts, theme, 0};
    plat_mp_send(b, sizeof(b));
}

void mp_send_rematch(void)
{
    P.mp_rematch_me = true;
    uint8_t b[2] = {PKT_REMATCH, 1};
    plat_mp_send(b, sizeof(b));
}

static void send_host_state(void)
{
    uint8_t b[18];
    b[0] = PKT_STATE;
    wr16(b + 1, (int16_t)(P.bx * 16.0f));
    wr16(b + 3, (int16_t)(P.by * 16.0f));
    wr16(b + 5, (int16_t)(P.bvx * 4.0f));
    wr16(b + 7, (int16_t)(P.bvy * 4.0f));
    b[9] = (uint8_t)((int8_t)(P.bspin * 100.0f));
    wr16(b + 10, (int16_t)(P.p1_x * 16.0f));
    b[12] = P.score_p1;
    b[13] = P.score_p2;
    b[14] = P.rally;
    uint8_t fl = (P.ball_fire ? 1u : 0u)
               | (P.serving ? 2u : 0u)
               | ((P.serve_who & 1u) << 2)
               | ((P.st == ST_GAMEOVER) ? 8u : 0u)
               | ((P.winner & 1u) << 4)
               | ((P.p1_charge & 3u) << 5);
    b[15] = fl;
    b[16] = s_pending_sfx;
    b[17] = P.p2_charge & 3u;
    s_pending_sfx = 0;
    plat_mp_send(b, sizeof(b));
}

static void send_guest_input(void)
{
    uint8_t b[7];
    b[0] = PKT_STATE; /* coalesces cleanly in BLE TX queue */
    wr16(b + 1, (int16_t)(P.p1_x * 16.0f));
    wr16(b + 3, (int16_t)(P.p1_vx * 4.0f));
    b[5] = (uint8_t)((P.p1_smash_win > 0 ? 1u : 0u) | (P.boot_down ? 2u : 0u));
    b[6] = 0xA5u;
    plat_mp_send(b, sizeof(b));
}

static void on_packet(const uint8_t *b, size_t n)
{
    if (n < 2) return;
    P.mp_rx_age = 0;
    P.mp_peer_ready = true;

    if (b[0] == PKT_STATE) {
        if (P.mp_is_host && n == 7 && b[6] == 0xA5u) {
            /* Guest's local bottom paddle -> mirror horizontally onto Host's top paddle! */
            float gx = (float)rd16(b + 1) / 16.0f;
            float gvx = (float)rd16(b + 3) / 4.0f;
            P.p2_target_x = (float)COURT_W - gx;
            P.p2_vx = -gvx;
            if (b[5] & 1u) P.p2_smash_win = 0.25f;
            if ((b[5] & 2u) && P.serving && P.serve_who == 1) P.serve_t = 0.0f;
        } else if (!P.mp_is_host && n >= 18) {
            /* Authoritative Host state -> mirror cleanly so Guest ALSO plays on bottom paddle! */
            float hbx = (float)rd16(b + 1) / 16.0f;
            float hby = (float)rd16(b + 3) / 16.0f;
            float hvx = (float)rd16(b + 5) / 4.0f;
            float hvy = (float)rd16(b + 7) / 4.0f;
            float hspin = (float)((int8_t)b[9]) / 100.0f;
            float hp1x = (float)rd16(b + 10) / 16.0f;
            uint8_t sh = b[12], sg = b[13], rally = b[14], fl = b[15], sfx = b[16], cg = b[17];

            /* Swap Host/Guest perspectives cleanly */
            uint8_t g_fl = (fl & 1u)                     /* fire */
                         | (fl & 2u)                     /* serving */
                         | ((((fl >> 2) ^ 1u) & 1u) << 2)/* flipped serve_who */
                         | (fl & 8u)                     /* gameover */
                         | ((((fl >> 4) ^ 1u) & 1u) << 4)/* flipped winner */
                         | ((cg & 3u) << 5);             /* guest's own charge -> p1_charge */
            P.p2_charge = (fl >> 5) & 3u;

            /* Mirror SFX (Host PING <-> Guest PONG, SCORE <-> LOSE_PT) */
            uint8_t msfx = sfx;
            if (sfx == SFX_PING + 1) msfx = SFX_PONG + 1;
            else if (sfx == SFX_PONG + 1) msfx = SFX_PING + 1;
            else if (sfx == SFX_SCORE + 1) msfx = SFX_LOSE_PT + 1;
            else if (sfx == SFX_LOSE_PT + 1) msfx = SFX_SCORE + 1;

            pong_apply_remote_state((float)COURT_W - hbx, (float)COURT_H - hby,
                                    -hvx, -hvy, -hspin, (float)COURT_W - hp1x,
                                    sg, sh, rally, g_fl, msfx);
        }
    } else if (b[0] == PKT_START && n >= 3) {
        if (!P.mp_is_host) {
            P.win_pts = b[1] >= 3 ? b[1] : 7;
            pong_start_match(MODE_2P_BLE);
            pong_set_banner("2P LINKED! GO!", 1.3f);
            plat_sfx(SFX_LINK);
        }
    } else if (b[0] == PKT_REMATCH) {
        P.mp_rematch_peer = true;
        if (P.st == ST_GAMEOVER) {
            if (P.mp_is_host && P.mp_rematch_me) {
                P.mp_rematch_me = P.mp_rematch_peer = false;
                pong_start_match(MODE_2P_BLE);
                mp_send_match_start(P.win_pts, P.save.theme);
            } else if (!P.mp_rematch_me) {
                pong_set_banner("P2 WANTS REMATCH!", 2.0f);
            }
        }
    }
}

void mp_tick(float dt)
{
    if (!P.mp_active) return;

    plat_mp_state_t prev = P.mp_state;
    P.mp_state = plat_mp_state();
    P.mp_is_host = plat_mp_is_host();
    P.mp_rssi = plat_mp_rssi();

    if (prev != PLAT_MP_CONNECTED && P.mp_state == PLAT_MP_CONNECTED) {
        plat_sfx(SFX_LINK);
        P.mp_rx_age = 0;
        s_hello_t = 0.25f;
        if (P.st == ST_LOBBY) {
            if (P.mp_is_host) {
                pong_start_match(MODE_2P_BLE);
                mp_send_match_start(P.win_pts, P.save.theme);
                pong_set_banner("HOST LINKED! GO!", 1.3f);
            } else {
                pong_set_banner("JOINED! STARTING", 1.3f);
            }
        }
    }

    if (prev == PLAT_MP_CONNECTED && P.mp_state != PLAT_MP_CONNECTED) {
        if (P.st == ST_PLAY || P.st == ST_GAMEOVER) {
            P.st = ST_LOBBY;
            P.mp_peer_ready = false;
            pong_set_banner("PEER LOST - SCAN", 2.0f);
        }
    }

    /* Drain incoming BLE packets */
    uint8_t rx[20];
    size_t n;
    while ((n = plat_mp_recv(rx, sizeof(rx))) > 0) {
        on_packet(rx, n);
    }

    if (P.mp_state != PLAT_MP_CONNECTED) return;

    P.mp_rx_age += dt;
    if (s_hello_t > 0) {
        s_hello_t -= dt;
        if (s_hello_t <= 0 && P.mp_is_host && P.st == ST_PLAY) {
            mp_send_match_start(P.win_pts, P.save.theme);
        }
    }

    /* Stream compact packets at ~40 Hz (every 25 ms) during active play or Game Over */
    P.mp_tx_acc += dt;
    if (P.mp_tx_acc >= 0.025f) {
        P.mp_tx_acc = 0;
        if (P.st == ST_PLAY || P.st == ST_GAMEOVER) {
            if (P.mp_is_host) send_host_state();
            else send_guest_input();
        }
    }
}

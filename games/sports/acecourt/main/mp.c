// ACE COURT — 2P Wireless BLE Watch-to-Watch Mirrored 3D Tennis Sync (40 Hz Coalesced).
#include "game_int.h"

#include <string.h>

enum {
    PKT_STATE   = 1, /* 20 B Host->Guest 3D ball+players+score OR 9 B Guest->Host input */
    PKT_START   = 2, /* 4 B  Host->Guest match launch (court, host_char, win_games) */
    PKT_REMATCH = 3, /* 2 B  Either->Other rematch ready */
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
    if (sfx_code > SFX_NONE && sfx_code < SFX_COUNT) s_pending_sfx = sfx_code;
}

void mp_start_auto(void)
{
    A.mp_active = true;
    A.mp_peer_ready = false;
    A.mp_rematch_me = false;
    A.mp_rematch_peer = false;
    A.mp_rx_age = 0;
    A.mp_tx_acc = 0;
    s_pending_sfx = 0;
    s_hello_t = 0;
    plat_mp_start(0);
}

void mp_start_role(bool host)
{
    A.mp_active = true;
    A.mp_peer_ready = false;
    A.mp_rematch_me = false;
    A.mp_rematch_peer = false;
    A.mp_rx_age = 0;
    A.mp_tx_acc = 0;
    s_pending_sfx = 0;
    s_hello_t = 0;
    plat_mp_start(host ? 1 : 2);
}

void mp_stop(void)
{
    plat_mp_stop();
    A.mp_active = false;
    A.mp_is_host = false;
    A.mp_peer_ready = false;
    A.mp_state = PLAT_MP_OFF;
    s_pending_sfx = 0;
}

void mp_send_start(uint8_t court, uint8_t host_ch)
{
    if (!A.mp_active || A.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[4] = {PKT_START, court, host_ch, A.win_games};
    plat_mp_send(b, sizeof(b));
}

void mp_send_rematch(void)
{
    A.mp_rematch_me = true;
    if (!A.mp_active || A.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[2] = {PKT_REMATCH, 1};
    plat_mp_send(b, sizeof(b));
}

static void send_host_state(void)
{
    uint8_t b[20];
    b[0] = PKT_STATE;
    wr16(b + 1,  (int16_t)(A.ball.x * 512.0f));
    wr16(b + 3,  (int16_t)(A.ball.y * 512.0f));
    wr16(b + 5,  (int16_t)(A.ball.z * 512.0f));
    wr16(b + 7,  (int16_t)(A.ball.vx * 128.0f));
    wr16(b + 9,  (int16_t)(A.ball.vy * 128.0f));
    wr16(b + 11, (int16_t)(A.ball.vz * 128.0f));
    int px = (int)(A.p[0].x * 100.0f); if (px < -127) px = -127; if (px > 127) px = 127;
    int py = (int)(A.p[0].y * 100.0f); if (py < -127) py = -127; if (py > 127) py = 127;
    b[13] = (uint8_t)(int8_t)px;
    b[14] = (uint8_t)(int8_t)py;
    b[15] = (uint8_t)((A.p[0].pts & 0x0Fu) | ((A.p[1].pts & 0x0Fu) << 4));
    b[16] = (uint8_t)((A.p[0].games & 3u)
                    | ((A.p[1].games & 3u) << 2)
                    | ((A.ph & 3u) << 4)
                    | ((A.server & 1u) << 6)
                    | ((A.st == ST_GAMEOVER ? 1u : 0u) << 7));
    b[17] = (uint8_t)((A.ball.shot_kind & 7u)
                    | ((A.p[0].swing_t > 0.0f ? 1u : 0u) << 3)
                    | ((A.winner == 1 ? 1u : 0u) << 4)
                    | ((A.p[1].swing_t > 0.0f ? 1u : 0u) << 5)
                    | ((A.ball.active ? 1u : 0u) << 6));
    b[18] = s_pending_sfx;
    b[19] = A.rally;
    s_pending_sfx = 0;
    plat_mp_send(b, sizeof(b));
}

static void send_guest_input(void)
{
    uint8_t b[9];
    b[0] = PKT_STATE;
    wr16(b + 1, (int16_t)(A.p[0].x * 512.0f));
    wr16(b + 3, (int16_t)(A.p[0].y * 512.0f));
    b[5] = (uint8_t)((A.p[0].swung_cmd ? 1u : 0u)
                   | ((A.p[0].req_shot & 7u) << 1)
                   | (A.boot_down ? 16u : 0u));
    int aim = (int)(A.p[0].req_aim * 100.0f); if (aim < -127) aim = -127; if (aim > 127) aim = 127;
    b[6] = (uint8_t)(int8_t)aim;
    b[7] = A.save.ch & 3u;
    b[8] = 0xACu;
    A.p[0].swung_cmd = false;
    plat_mp_send(b, sizeof(b));
}

static void on_packet(const uint8_t *b, size_t n)
{
    if (n < 2) return;
    A.mp_rx_age = 0;
    A.mp_peer_ready = true;

    if (b[0] == PKT_START && n >= 4 && !A.mp_is_host) {
        uint8_t court = b[1] % COURT_COUNT;
        uint8_t host_ch = b[2] % CHAR_COUNT;
        A.win_games = b[3] ? b[3] : 2;
        A.mp_rematch_me = false;
        A.mp_rematch_peer = false;
        uint8_t my_ch = A.save.ch % CHAR_COUNT;
        if (my_ch == host_ch) my_ch = (uint8_t)((host_ch + 1) % CHAR_COUNT);
        ac_start_match(MODE_BLE_2P, court, A.diff, my_ch, host_ch);
        ac_set_callout("2P BLE LINKED!", "YOUR COURT BELOW", AC_COL_GOLD, 1.4f);
        plat_sfx(SFX_LINK);
        return;
    }

    if (b[0] == PKT_REMATCH) {
        A.mp_rematch_peer = true;
        if (A.st == ST_GAMEOVER && A.mp_is_host && A.mp_rematch_me) {
            A.mp_rematch_me = A.mp_rematch_peer = false;
            ac_start_match(MODE_BLE_2P, A.court, A.diff, A.p[0].ch, A.p[1].ch);
            mp_send_start(A.court, A.p[0].ch);
        }
        return;
    }

    if (b[0] == PKT_STATE) {
        if (A.mp_is_host && n >= 9 && b[8] == 0xACu) {
            /* Guest's local bottom court coords -> mirror onto Host's far top player p[1]! */
            float gx = (float)rd16(b + 1) / 512.0f;
            float gy = (float)rd16(b + 3) / 512.0f;
            A.p[1].tx = -gx;
            A.p[1].ty = -gy;
            if (b[5] & 1u) {
                A.p[1].swung_cmd = true;
                A.p[1].req_shot = (b[5] >> 1) & 7u;
                A.p[1].req_aim = -(float)((int8_t)b[6]) / 100.0f;
            }
            if ((b[5] & 16u) && A.ph == PH_SERVE_WAIT && A.server == 1) {
                A.p[1].swung_cmd = true;
            }
            A.p[1].ch = b[7] & 3u;
        } else if (!A.mp_is_host && n >= 20) {
            /* Authoritative Host state -> mirror so Guest ALSO plays from bottom camera! */
            A.ball.x  = -(float)rd16(b + 1) / 512.0f;
            A.ball.y  = -(float)rd16(b + 3) / 512.0f;
            A.ball.z  =  (float)rd16(b + 5) / 512.0f;
            A.ball.vx = -(float)rd16(b + 7) / 128.0f;
            A.ball.vy = -(float)rd16(b + 9) / 128.0f;
            A.ball.vz =  (float)rd16(b + 11) / 128.0f;
            A.ball.shot_kind = b[17] & 7u;
            A.ball.active = (b[17] & 64u) != 0;

            A.p[1].tx = -(float)((int8_t)b[13]) / 100.0f;
            A.p[1].ty = -(float)((int8_t)b[14]) / 100.0f;
            if ((b[17] & 8u) && A.p[1].swing_t <= 0.0f) A.p[1].swing_t = 0.24f;
            if ((b[17] & 32u) && A.p[0].swing_t <= 0.0f) A.p[0].swing_t = 0.24f;

            /* Swap Host/Guest scores so p[0] is always Guest locally */
            A.p[1].pts   = b[15] & 0x0Fu;
            A.p[0].pts   = (b[15] >> 4) & 0x0Fu;
            A.p[1].games = b[16] & 3u;
            A.p[0].games = (b[16] >> 2) & 3u;
            A.ph         = (phase_t)((b[16] >> 4) & 3u);
            A.server     = ((b[16] >> 6) & 1u) ^ 1u;
            A.rally      = b[19];
            if (A.rally > A.max_rally) A.max_rally = A.rally;

            if ((b[16] & 128u) && A.st != ST_GAMEOVER) {
                A.st = ST_GAMEOVER;
                bool host_p2_won = (b[17] & 16u) != 0;
                A.winner = host_p2_won ? 0 : 1; /* Host's p[1] == Guest's p[0] */
                if (A.winner == 0) {
                    A.save.ble_wins++;
                    ac_save_persist();
                }
            }
            if (b[18] > SFX_NONE && b[18] < SFX_COUNT) {
                plat_sfx((sfx_t)b[18]);
            }
            ac_predict_landing();
        }
    }
}

void mp_tick(float dt)
{
    if (!A.mp_active) return;

    plat_mp_state_t prev = A.mp_state;
    A.mp_state = plat_mp_state();
    A.mp_is_host = plat_mp_is_host();
    A.mp_rssi = plat_mp_rssi();

    if (prev != PLAT_MP_CONNECTED && A.mp_state == PLAT_MP_CONNECTED) {
        plat_sfx(SFX_LINK);
        A.mp_rx_age = 0;
        if (A.st == ST_LOBBY && A.mp_is_host) {
            uint8_t p1c = A.save.ch % CHAR_COUNT;
            uint8_t p2c = (uint8_t)((p1c + 1) % CHAR_COUNT);
            ac_start_match(MODE_BLE_2P, A.court, A.diff, p1c, p2c);
            mp_send_start(A.court, p1c);
            ac_set_callout("2P BLE LINKED!", "SERVE TO START!", AC_COL_GOLD, 1.4f);
        }
    }

    if (prev == PLAT_MP_CONNECTED && A.mp_state != PLAT_MP_CONNECTED) {
        if (A.st == ST_PLAY) {
            A.mode = MODE_QUICK_1P;
            ac_set_callout("PEER LEFT!", "AI TOOK OVER", AC_COL_GOLD, 1.8f);
        }
    }

    uint8_t rx[20];
    size_t n;
    while ((n = plat_mp_recv(rx, sizeof(rx))) > 0) {
        on_packet(rx, n);
    }

    if (A.mp_state != PLAT_MP_CONNECTED) return;

    A.mp_rx_age += dt;
    A.mp_tx_acc += dt;
    if (A.mp_tx_acc >= 0.025f) {
        A.mp_tx_acc = 0;
        if (A.st == ST_PLAY || A.st == ST_GAMEOVER) {
            if (A.mp_is_host) send_host_state();
            else send_guest_input();
        }
    }
    if (A.st == ST_GAMEOVER && A.mp_is_host && A.mp_rematch_me && A.mp_rematch_peer) {
        s_hello_t += dt;
        if (s_hello_t > 0.1f) {
            s_hello_t = 0;
            A.mp_rematch_me = A.mp_rematch_peer = false;
            ac_start_match(MODE_BLE_2P, A.court, A.diff, A.p[0].ch, A.p[1].ch);
            mp_send_start(A.court, A.p[0].ch);
        }
    }
}

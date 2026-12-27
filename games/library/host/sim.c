// PC simulator & visual contact-sheet test suite for Pure HD-2D Arcade Room OS (232x232 RGB565).
// Tests:
//   - Big-control (>=50x50) Avatar Creator & watch NVS persistence
//   - Pure HUD-free Full-Screen Arcade Room (zero top/bottom controls!)
//   - Big-control (>=50x50) Quick Menu (opened by tapping own 48x60 Avatar)
//   - ParkLink 10-Player BLE+LAN+WAN+NET sync & IP-to-Room-Code CRC-5 codec
//   - Procedural Zero-Reflash Auto-Expanding Arcade Algorithm (8 -> 28 -> 64 games, procedural CRT art & server icon16!)
//   - Single-press PWR toggle (Arcade <-> sync + Classic Library Shelf) & Hold PWR power-off!
#include "lib.h"
#include "lib_int.h"
#include "gfx.h"
#include "park_link.h"
#include "park_world.h"
#include "cart_voice_codec.h"
#include "png.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double host_t = 0.0;
extern bool host_play_called;
extern bool host_installing;
extern int  host_sync_count;
extern int  host_poweroff_count;
extern int  host_avatar_saves;
extern int  host_handoff_saves;
extern int  host_ptt_sends;
extern bool host_ptt_recording;
extern int  host_voice_replays;
extern int  host_voice_deletes;
extern bool host_defer_wifi_join;
extern void host_reset_avatar(bool registered);
extern void host_set_battery(int pct, bool charging, bool usb, bool present);
extern void host_complete_wifi_join(bool ok, const char *err_msg);

#define MAX_SNAPS 24
static uint16_t s_snaps[MAX_SNAPS][LW * LH];
static char     s_names[MAX_SNAPS][32];
static int      s_nsnaps = 0;

static void step_time(double secs)
{
    const double dt = 1.0 / 30.0;
    int steps = (int)(secs / dt + 0.5);
    if (steps < 1) steps = 1;
    for (int i = 0; i < steps; i++) {
        host_t += dt;
        lib_tick((float)host_t, (float)dt);
    }
}

static void tap(float x, float y, double after_s)
{
    lib_ev_t dn = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
    lib_ev_t up = {.type = EV_TOUCH_UP,   .x = x, .y = y};
    lib_post(&dn);
    step_time(0.05);
    lib_post(&up);
    step_time(after_s);
}

static void render_frame(uint16_t *out)
{
    memset(out, 0, LW * LH * sizeof(uint16_t));
    lib_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        uint16_t band[LWP * TILE];
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        lib_draw(&B);
        for (int y = y0; y < y1; y++)
            memcpy(out + y * LW, band + (y - y0) * LWP, LW * sizeof(uint16_t));
    }
}

static void snap(const char *label)
{
    if (s_nsnaps >= MAX_SNAPS) return;
    render_frame(s_snaps[s_nsnaps]);
    snprintf(s_names[s_nsnaps], sizeof(s_names[0]), "%.31s", label);
    s_nsnaps++;
}

static void write_sheet(const char *path, int cols)
{
    if (s_nsnaps <= 0) return;
    if (cols < 1) cols = 4;
    int rows = (s_nsnaps + cols - 1) / cols;
    int pad = 8;
    int cw = LW + pad, ch = LH + pad;
    int W = cols * cw + pad, H = rows * ch + pad;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    for (int i = 0; i < s_nsnaps; i++) {
        int gx = (i % cols) * cw + pad;
        int gy = (i / cols) * ch + pad;
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c = s_snaps[i][y * LW + x];
                uint8_t *p = rgb + ((gy + y) * W + (gx + x)) * 3;
                p[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
                p[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
                p[2] = (uint8_t)((c & 31) * 255 / 31);
            }
        }
    }
    png_write(path, rgb, W, H);
    free(rgb);
    printf("sheet %s:", path);
    for (int i = 0; i < s_nsnaps; i++) printf(" [%s]", s_names[i]);
    putchar('\n');
}

static void fill_base_8_games(lib_game_t *g)
{
    memset(g, 0, sizeof(lib_game_t) * 8);
    snprintf(g[0].id, 24, "monvale");   snprintf(g[0].name, 24, "MONSTER VALE"); snprintf(g[0].genre, 20, "RPG 1-2P BLE");    snprintf(g[0].ver, 16, "2.4.0"); g[0].size = 787968; g[0].shell = 0; g[0].icon = 0;
    snprintf(g[1].id, 24, "minigp");    snprintf(g[1].name, 24, "MINI GP");      snprintf(g[1].genre, 20, "RACER 1-2P BLE");  snprintf(g[1].ver, 16, "1.2.0"); g[1].size = 747088; g[1].shell = 1; g[1].icon = 1;
    snprintf(g[2].id, 24, "ringroad");  snprintf(g[2].name, 24, "RING ROAD");    snprintf(g[2].genre, 20, "CITY 1-2P BLE");   snprintf(g[2].ver, 16, "1.5.0"); g[2].size = 757280; g[2].shell = 2; g[2].icon = 2;
    snprintf(g[3].id, 24, "lamplight"); snprintf(g[3].name, 24, "LAMPLIGHT");    snprintf(g[3].genre, 20, "JRPG 1-2P BLE");   snprintf(g[3].ver, 16, "2.0.0"); g[3].size = 776544; g[3].shell = 3; g[3].icon = 3;
    snprintf(g[4].id, 24, "chomp");     snprintf(g[4].name, 24, "CHOMP PET");    snprintf(g[4].genre, 20, "PET 1P VOICE");    snprintf(g[4].ver, 16, "2.1.0"); g[4].size = 758880; g[4].shell = 4; g[4].icon = 4;
    snprintf(g[5].id, 24, "gigawatt");  snprintf(g[5].name, 24, "GIGAWATT");     snprintf(g[5].genre, 20, "ARCADE 1-2P");     snprintf(g[5].ver, 16, "1.2.1"); g[5].size = 703552; g[5].shell = 5; g[5].icon = 5;
    snprintf(g[6].id, 24, "bombblitz"); snprintf(g[6].name, 24, "BOMB BLITZ");   snprintf(g[6].genre, 20, "ARCADE 1-2P BLE"); snprintf(g[6].ver, 16, "1.0.0"); g[6].size = 766912; g[6].shell = 6; g[6].icon = 19;
    snprintf(g[7].id, 24, "acecourt");  snprintf(g[7].name, 24, "ACE COURT");    snprintf(g[7].genre, 20, "SPORTS 1-2P BLE"); snprintf(g[7].ver, 16, "1.6.1"); g[7].size = 795000; g[7].shell = 7; g[7].icon = 20;
    snprintf(g[0].notes[0], 26, "64 BIT-PACKED MONS");
    snprintf(g[0].notes[1], 26, "SHARED ARCADE AVATAR");
    g[0].note_n = 2;
}

static void seed_mock_catalog(void)
{
    lib_game_t g[8];
    fill_base_8_games(g);

    lib_slot_t sl = {.valid = true, .slot = 0};
    snprintf(sl.id, sizeof(sl.id), "monvale");
    snprintf(sl.ver, sizeof(sl.ver), "2.3.0");
    lib_on_slot(&sl);

    lib_net_status_t st = {0};
    st.wifi = WIFI_CONNECTED;
    st.synced = true;
    snprintf(st.ssid, sizeof(st.ssid), "HOME-WIFI");
    snprintf(st.ip, sizeof(st.ip), "192.168.1.42");
    snprintf(st.server_url, sizeof(st.server_url), "https://retro-cartridge-vault.vercel.app");
    lib_on_net_status(&st);
    lib_on_catalog(g, 8);
}

/* Dynamically push 28 games over Wi-Fi (ZERO OS REFLASH!) including:
 *   - Brand-new game "starquest" with LIB_ICON_AUTO (procedural unique CRT art!)
 *   - Brand-new game "neonpong" with server-sent custom 16x16 ASCII icon16 art!
 *   - 18 more brand-new future games to verify dynamic 4x2 -> 6x5 arcade expansion! */
static void push_auto_expanded_28_games(void)
{
    lib_game_t *g = calloc(28, sizeof(lib_game_t));
    fill_base_8_games(g);

    /* Index 8: Brand-new unseen game using procedural arcade CRT art (zero OS reflash!) */
    snprintf(g[8].id, 24, "starquest");
    snprintf(g[8].name, 24, "STAR QUEST");
    snprintf(g[8].genre, 20, "SPACE RPG 1-2P");
    snprintf(g[8].ver, 16, "1.0.0");
    g[8].size = 640000; g[8].shell = 5; g[8].icon = LIB_ICON_AUTO;

    /* Index 9: Brand-new unseen game with server-sent custom 16x16 pixel art (zero OS reflash!) */
    snprintf(g[9].id, 24, "neonpong");
    snprintf(g[9].name, 24, "NEON PONG");
    snprintf(g[9].genre, 20, "CYBER ARCADE");
    snprintf(g[9].ver, 16, "1.0.0");
    g[9].size = 512000; g[9].shell = 7; g[9].icon = LIB_ICON_AUTO;
    static const char *const NEON_ART[16] = {
        "KKKKKKKKKKKKKKKK",
        "KccccccccccccccK",
        "KcKKKKKKKKKKKKcK",
        "KcKPPKKKKKKccKcK",
        "KcKPPKKKKKKccKcK",
        "KcKPPKKWWKKccKcK",
        "KcKPPKKYYKKccKcK",
        "KcKPPKKKKKKccKcK",
        "KcKKKKKKKKKKKKcK",
        "KcKKKYYYYYYKKKcK",
        "KcKKYWWWWWWYKKcK",
        "KcKKKYYYYYYKKKcK",
        "KcKKKKKKKKKKKKcK",
        "KcKKKKKKKKKKKKcK",
        "KPPPPPPPPPPPPPPK",
        "KKKKKKKKKKKKKKKK",
    };
    for (int r = 0; r < 16; r++) memcpy(g[9].icon16 + r * 16, NEON_ART[r], 16);
    g[9].icon16[256] = '\0';

    static const char *const GENRES[4] = {"RPG QUEST", "TURBO RACE", "NEON ARCADE", "SPACE CYBER"};
    for (int i = 10; i < 28; i++) {
        snprintf(g[i].id, 24, "futuregame%d", i);
        snprintf(g[i].name, 24, "NEW CART %d", i);
        snprintf(g[i].genre, 20, "%s", GENRES[i & 3]);
        snprintf(g[i].ver, 16, "1.0.0");
        g[i].size = 550000;
        g[i].shell = (uint8_t)(i & 7);
        g[i].icon = LIB_ICON_AUTO;
    }

    lib_on_catalog(g, 28);
    free(g);
}

/* Inject 9 realistic diverse remote peers across BLE, LAN UDP, Direct WAN, and Internet Relay (10P total!) */
static void inject_9_remote_players(uint16_t room_id, float cx, float cy)
{
    static const struct {
        uint16_t id;
        const char *name;
        uint8_t demo, skin, hair, hcol, body, gen, age, outfit, acc;
        float dx, dy;
        uint8_t tier;
    } PEERS[9] = {
        {0x5001, "MAYA",  AV_DEMO_BLACK,       AV_SKIN_UMBER,     AV_HAIR_AFRO,     AV_HCOL_BLACK,    AV_BODY_PLUS,    AV_GEN_FEM,  AV_AGE_ADULT, AV_OUTFIT_PINK,   AV_ACC_PARK_EARS, -62,   4, PL_LINK_BLE},
        {0x5002, "KAI",   AV_DEMO_EAST_ASIAN,  AV_SKIN_PEACH,     AV_HAIR_SPIKY,    AV_HCOL_BLUE,     AV_BODY_SLIM,    AV_GEN_MASC, AV_AGE_TEEN,  AV_OUTFIT_BLUE,   AV_ACC_CAP,        62,   4, PL_LINK_BLE},
        {0x5003, "ZARA",  AV_DEMO_MID_EAST,    AV_SKIN_OLIVE,     AV_HAIR_HIJAB,    AV_HCOL_BLACK,    AV_BODY_AVERAGE, AV_GEN_FEM,  AV_AGE_ADULT, AV_OUTFIT_PURPLE, AV_ACC_GLASSES,  -128,   8, PL_LINK_BLE},
        {0x5004, "MATEO", AV_DEMO_LATINO,      AV_SKIN_CARAMEL,   AV_HAIR_CURLY,    AV_HCOL_DK_BROWN, AV_BODY_BROAD,   AV_GEN_MASC, AV_AGE_ADULT, AV_OUTFIT_GOLD,   AV_ACC_SHADES,    128,   8, PL_LINK_LAN},
        {0x5005, "PRIYA", AV_DEMO_SOUTH_ASIAN, AV_SKIN_CHESTNUT,  AV_HAIR_LONG,     AV_HCOL_BLACK,    AV_BODY_SLIM,    AV_GEN_FEM,  AV_AGE_TEEN,  AV_OUTFIT_TEAL,   AV_ACC_BOW,       -58, -42, PL_LINK_LAN},
        {0x5006, "ELDER", AV_DEMO_EUROPEAN,    AV_SKIN_PORCELAIN, AV_HAIR_BALD,     AV_HCOL_SILVER,   AV_BODY_BROAD,   AV_GEN_MASC, AV_AGE_ELDER, AV_OUTFIT_GREEN,  AV_ACC_GLASSES,     4,  54, PL_LINK_LAN},
        {0x5007, "TALA",  AV_DEMO_INDIGENOUS,  AV_SKIN_CARAMEL,   AV_HAIR_LOCS,     AV_HCOL_BLACK,    AV_BODY_AVERAGE, AV_GEN_NB,   AV_AGE_TEEN,  AV_OUTFIT_ORANGE, AV_ACC_BANDANA,    58, -42, PL_LINK_WAN},
        {0x5008, "LILI",  AV_DEMO_EAST_ASIAN,  AV_SKIN_GOLDEN,    AV_HAIR_PIGTAILS, AV_HCOL_PINK,     AV_BODY_SLIM,    AV_GEN_FEM,  AV_AGE_KID,   AV_OUTFIT_RED,    AV_ACC_CROWN,     -58,  96, PL_LINK_NET},
        {0x5009, "OMAR",  AV_DEMO_BLACK,       AV_SKIN_EBONY,     AV_HAIR_FADE,     AV_HCOL_BLACK,    AV_BODY_BROAD,   AV_GEN_MASC, AV_AGE_ADULT, AV_OUTFIT_BLUE,   AV_ACC_PARK_EARS,  58,  96, PL_LINK_NET},
    };

    for (int i = 0; i < 9; i++) {
        cart_avatar_t av;
        cart_avatar_default(&av);
        av.demo = PEERS[i].demo; av.skin = PEERS[i].skin; av.hair_style = PEERS[i].hair;
        av.hair_color = PEERS[i].hcol; av.body = PEERS[i].body; av.gender = PEERS[i].gen;
        av.age = PEERS[i].age; av.outfit = PEERS[i].outfit; av.accessory = PEERS[i].acc;
        snprintf(av.name, sizeof(av.name), "%s", PEERS[i].name);

        park_link_t tmp;
        park_link_init(&tmp, PEERS[i].id, &av);
        tmp.local.in_party = (i >= 3);
        tmp.local.is_host  = (i == 3);
        tmp.local.room_id  = (i >= 3) ? room_id : 0;
        tmp.local.x = cx + PEERS[i].dx;
        tmp.local.y = cy + PEERS[i].dy;
        tmp.local.dir = (uint8_t)(i & 3);
        tmp.local.emote = (i == 0) ? PL_EMOTE_WAVE : (i == 7 ? PL_EMOTE_HEART : PL_EMOTE_NONE);
        tmp.local.lan_ipv4 = 0xC0A80164u + (uint32_t)i;

        if (PEERS[i].tier == PL_LINK_BLE) {
            uint8_t b[PARK_BLE_BEACON_LEN];
            park_ble_encode(&tmp, b);
            lib_on_park_ble_beacon(b, PARK_BLE_BEACON_LEN, (int8_t)(-52 - i * 4));
        } else if (PEERS[i].tier == PL_LINK_LAN || PEERS[i].tier == PL_LINK_WAN) {
            uint8_t u[PARK_UDP_PKT_LEN];
            park_udp_encode(&tmp, PL_UDP_STATE, u);
            lib_on_park_udp_packet(u, PARK_UDP_PKT_LEN, tmp.local.lan_ipv4, PARK_UDP_PORT_BASE,
                                   PEERS[i].tier == PL_LINK_LAN);
        } else {
            lib_on_park_relay_peer(PEERS[i].id, room_id, false, cart_avatar_pack(&av),
                                   av.name, tmp.local.x, tmp.local.y, AV_DIR_DOWN,
                                   tmp.local.emote, PARK_RIDE_NONE, PARK_RIDE_NONE, 0, tmp.local.lan_ipv4);
        }
    }
}

static int test_unit_codecs_and_layout(void)
{
    int fails = 0;

    /* 1. IPv4 <-> Crockford Base32 Room Code CRC-5 tests */
    static const char *IPS[4] = {"192.168.1.42", "203.0.113.77", "10.0.0.1", "44.210.98.12"};
    for (int i = 0; i < 4; i++) {
        char code[PARK_CODE_LEN];
        if (!cart_parkcode_encode_ip(IPS[i], (uint8_t)i, code)) { fails++; continue; }
        cart_parkcode_t dec;
        char ip_back[16];
        if (!cart_parkcode_decode(code, &dec)) { fails++; continue; }
        cart_ipv4_format(dec.ipv4, ip_back);
        if (strcmp(ip_back, IPS[i]) != 0 || dec.port != PARK_UDP_PORT_BASE + i) fails++;
        for (int pos = 0; pos < 9; pos++) {
            if (pos == 4) continue;
            char bad[PARK_CODE_LEN];
            snprintf(bad, sizeof(bad), "%s", code);
            bad[pos] = (bad[pos] == '0') ? '1' : '0';
            cart_parkcode_t tmp;
            if (cart_parkcode_decode(bad, &tmp)) fails++;
        }
        printf("PARKCODE OK: %s -> %s -> %s:%u\n", IPS[i], code, ip_back, (unsigned)dec.port);
    }

    /* 2. Avatar DNA round-trip tests */
    for (int d = 0; d < AV_DEMO_COUNT; d++) {
        cart_avatar_t a, b;
        cart_avatar_default(&a);
        cart_avatar_apply_demo(&a, (uint8_t)d);
        a.skin = (uint8_t)(d % AV_SKIN_COUNT);
        a.hair_style = (uint8_t)((d * 2) % AV_HAIR_COUNT);
        a.hair_color = (uint8_t)((d + 3) % AV_HCOL_COUNT);
        a.body = (uint8_t)(d % AV_BODY_COUNT);
        a.gender = (uint8_t)(d % AV_GEN_COUNT);
        a.age = (uint8_t)(d % AV_AGE_COUNT);
        a.outfit = (uint8_t)(d % AV_OUTFIT_COUNT);
        a.accessory = (uint8_t)(d % AV_ACC_COUNT);
        uint32_t dna = cart_avatar_pack(&a);
        cart_avatar_default(&b);
        cart_avatar_unpack(dna, &b);
        if (a.demo != b.demo || a.skin != b.skin || a.hair_style != b.hair_style ||
            a.hair_color != b.hair_color || a.body != b.body || a.gender != b.gender ||
            a.age != b.age || a.outfit != b.outfit || a.accessory != b.accessory) {
            printf("AVATAR DNA MISMATCH demo=%d\n", d);
            fails++;
        }
    }

    /* 3. Procedural Auto-Expanding Arcade Layout Algorithm stress test (1..64 games!) */
    lib_game_t *all = calloc(LIB_MAX_GAMES, sizeof(lib_game_t));
    park_ride_pad_t *pads = calloc(LIB_MAX_GAMES, sizeof(park_ride_pad_t));
    static const int COUNTS[] = {1, 2, 4, 5, 8, 16, 19, 25, 36, 37, 64};
    for (int ci = 0; ci < (int)(sizeof(COUNTS) / sizeof(COUNTS[0])); ci++) {
        int n = COUNTS[ci];
        for (int i = 0; i < n; i++) {
            snprintf(all[i].id, 24, "game_%02d", i);
            snprintf(all[i].name, 24, "GAME %02d", i);
            snprintf(all[i].genre, 20, "%s", (i % 5 == 0) ? "MYSTERY" : (i % 4 == 0 ? "RPG" : (i % 4 == 1 ? "RACE" : (i % 4 == 2 ? "ARCADE" : "SPACE"))));
        }
        park_world_t w;
        park_world_layout_rides(all, n, pads, &w);
        if (!park_world_walkable(&w, w.spawn_x, w.spawn_y, pads, n)) {
            printf("LAYOUT FAIL n=%d: spawn (%.0f,%.0f) not walkable!\n", n, w.spawn_x, w.spawn_y);
            fails++;
        }
        for (int i = 0; i < n; i++) {
            if (!pads[i].used) { printf("LAYOUT FAIL n=%d: game %d not placed!\n", n, i); fails++; }
            if (!park_world_walkable(&w, pads[i].ent_x, pads[i].ent_y, pads, n)) {
                printf("LAYOUT FAIL n=%d: game %d mat (%.0f,%.0f) not walkable!\n", n, i, pads[i].ent_x, pads[i].ent_y);
                fails++;
            }
            for (int j = i + 1; j < n; j++) {
                if (pads[i].tx == pads[j].tx && pads[i].ty == pads[j].ty) {
                    printf("LAYOUT FAIL n=%d: overlap %d & %d!\n", n, i, j);
                    fails++;
                }
            }
        }
    }
    /* Test zero-click automatic 2-watch BLE auto-join across different room sizes! */
    cart_avatar_t av1, av2;
    cart_avatar_default(&av1); snprintf(av1.name, sizeof(av1.name), "WATCH1");
    cart_avatar_default(&av2); snprintf(av2.name, sizeof(av2.name), "WATCH2");
    park_link_t w1, w2;
    park_link_init(&w1, 0xBB90u, &av1);
    park_link_init(&w2, 0xB7A8u, &av2);
    park_link_set_local_ip(&w1, 0xC0A8443Du, 0, true);  /* Watch 1 online LAN */
    park_link_set_local_ip(&w2, 0, 0, false);           /* Watch 2 offline BLE-only */
    uint8_t b1[PARK_BLE_BEACON_LEN], b2[PARK_BLE_BEACON_LEN];
    for (int round = 0; round < 3; round++) {
        park_ble_encode(&w1, b1);
        park_ble_encode(&w2, b2);
        park_ble_ingest(&w1, b2, PARK_BLE_BEACON_LEN, -55, (float)(round + 1));
        park_ble_ingest(&w2, b1, PARK_BLE_BEACON_LEN, -55, (float)(round + 1));
    }
    if (!w1.local.in_party || !w2.local.in_party ||
        w1.local.room_id == 0 || w1.local.room_id != w2.local.room_id ||
        w1.party_count != 2 || w2.party_count != 2) {
        printf("AUTO-JOIN BLE FAIL: w1=(in=%d rid=%04X n=%d) w2=(in=%d rid=%04X n=%d)\n",
               w1.local.in_party, w1.local.room_id, w1.party_count,
               w2.local.in_party, w2.local.room_id, w2.party_count);
        fails++;
    } else {
        printf("AUTO-JOIN BLE OK: WATCH1(LAN)+WATCH2(OFFLINE) auto-linked room=%04X (%s) party=2/10!\n",
               w1.local.room_id, w1.local.room_code);
    }

    /* Test full 5.0-second (40,000 samples -> 20,000 B -> 93 chunks) 8 kHz IMA ADPCM + "PV01" reassembly & dedup! */
    int16_t *pcm = malloc(VOICE_MAX_SAMPLES * sizeof(int16_t));
    uint8_t *enc = malloc(VOICE_MAX_ADPCM);
    uint8_t *rxbuf = malloc(VOICE_MAX_ADPCM);
    int n_samp = 0;
    while (n_samp < VOICE_MAX_SAMPLES) {
        int take = (VOICE_MAX_SAMPLES - n_samp > 6000) ? 6000 : (VOICE_MAX_SAMPLES - n_samp);
        n_samp += voice_synth_test_clip(pcm + n_samp, take);
    }
    voice_normalize_pcm(pcm, n_samp);
    size_t enc_n = voice_adpcm_encode(pcm, n_samp, enc, VOICE_MAX_ADPCM);
    voice_rx_t vrx;
    voice_rx_init(&vrx, rxbuf);
    int n_chunks = (int)((enc_n + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA);
    bool got_clip = false;
    for (int ci = 0; ci < n_chunks; ci++) {
        uint8_t pkt[VOICE_PKT_MAX];
        int plen = voice_pack_chunk(pkt, 7, 0x5001u, "MAYA", enc, enc_n, ci);
        if (voice_rx_feed(&vrx, pkt, plen, 1000000LL + ci * 10000LL)) got_clip = true;
    }
    if (!got_clip || vrx.total_bytes != enc_n || memcmp(rxbuf, enc, enc_n) != 0) {
        printf("VOICE CODEC/REASM FAIL: got=%d bytes=%u/%u\n", (int)got_clip, (unsigned)vrx.total_bytes, (unsigned)enc_n);
        fails++;
    } else {
        /* Duplicate packet must be ignored (BLE + LAN dedup) */
        uint8_t dup[VOICE_PKT_MAX];
        int dlen = voice_pack_chunk(dup, 7, 0x5001u, "MAYA", enc, enc_n, 0);
        if (voice_rx_feed(&vrx, dup, dlen, 2000000LL)) {
            printf("VOICE DEDUP FAIL!\n");
            fails++;
        } else {
            printf("VOICE ADPCM+PV01 5s OK: %d samples -> %u B (%d chunks), exact bit-for-bit reassembly & dedup!\n",
                   n_samp, (unsigned)enc_n, n_chunks);
        }
    }
    free(pcm); free(enc); free(rxbuf);

    /* Test Anti-Alias Decimator + STFT Wiener Denoiser + Reconstruction Filter SNR improvement! */
    {
        const int N16 = 32000; /* 2.0 s @ 16 kHz: 0.6s noisy silence + 0.8s noisy speech + 0.6s noisy silence */
        int16_t *st16 = calloc((size_t)N16 * 2, sizeof(int16_t));
        int16_t *d8   = calloc((size_t)(N16 / 2), sizeof(int16_t));
        uint32_t rng = 0x13579BDFu;
        for (int i = 0; i < N16; i++) {
            rng = rng * 1664525u + 1013904223u;
            float hiss = ((float)((int32_t)(rng >> 16) - 32768) / 32768.0f) * 700.0f;
            float alias_tone = sinf(2.0f * 3.14159265f * 6000.0f * (float)i / 16000.0f) * 1800.0f;
            float speech = (i >= 9600 && i < 22400)
                ? (sinf(2.0f * 3.14159265f * 650.0f * (float)i / 16000.0f) * 1600.0f +
                   sinf(2.0f * 3.14159265f * 1350.0f * (float)i / 16000.0f) * 900.0f)
                : 0.0f;
            /* Inject a loud transient plosive/click spike to prove AGC doesn't crush normal speech volume! */
            float pop = (i >= 10000 && i < 10160) ? 20000.0f * sinf(2.0f * 3.14159265f * 900.0f * (float)i / 16000.0f) : 0.0f;
            int32_t v = (int32_t)(speech + pop + hiss + alias_tone);
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            st16[i * 2] = (int16_t)v;
        }
        voice_decim_t dm;
        voice_decim_init(&dm);
        int n8 = voice_decim_stereo_16k_to_8k(&dm, st16, N16, d8, N16 / 2);
        double sil_in = 0.0, sp_in = 0.0;
        for (int i = 800; i < 4000; i++) sil_in += (double)d8[i] * d8[i];
        for (int i = 5600; i < 10800; i++) sp_in += (double)d8[i] * d8[i];
        float snr_in = 10.0f * log10f((float)((sp_in / 5200.0) / (sil_in / 3200.0 + 1.0)));

        voice_normalize_pcm(d8, n8);
        double sil_out = 0.0, sp_out = 0.0;
        for (int i = 800; i < 4000; i++) sil_out += (double)d8[i] * d8[i];
        for (int i = 5600; i < 10800; i++) sp_out += (double)d8[i] * d8[i];
        float snr_out = 10.0f * log10f((float)((sp_out / 5200.0) / (sil_out / 3200.0 + 1.0)));
        float speech_rms = sqrtf((float)(sp_out / 5200.0));
        printf("VOICE STFT DENOISER OK: SNR %.1f dB -> %.1f dB (+%.1f dB gain!), loud_speech_rms=%.0f\n",
               snr_in, snr_out, snr_out - snr_in, speech_rms);
        if (snr_out - snr_in < 12.0f || speech_rms < 7500.0f) {
            printf("VOICE DENOISER FAIL: insufficient SNR gain (%.1f dB) or RMS (%.0f)!\n", snr_out - snr_in, speech_rms);
            fails++;
        }
        free(st16); free(d8);
    }

    printf("PROCEDURAL LAYOUT OK: tested 1..64 games (0 overlaps, all spawns & mats walkable!)\n");
    free(all);
    free(pads);
    return fails;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    int fails = test_unit_codecs_and_layout();
    char st[400];

    host_reset_avatar(false);
    lib_init();
    seed_mock_catalog();
    uint32_t pub_ip = 0;
    cart_ipv4_parse("203.0.113.77", &pub_ip);
    lib_on_park_transport_ready(true, true, true, pub_ip);
    step_time(0.25);

    lib_status(st, sizeof(st));
    printf("STATE1 (first boot): %s\n", st);
    if (!strstr(st, "mode=AVATAR")) fails++;
    snap("01_big_avatar_creator");

    /* Test 360-deg avatar spin (all 4 directions: DOWN->RIGHT->UP->LEFT->DOWN) */
    uint8_t seen_dirs = 0;
    for (int d = 0; d < 4; d++) {
        seen_dirs |= (uint8_t)(1u << (L.av_preview_dir & 3u));
        tap(116, 52, 0.05);
    }
    if (seen_dirs != 0x0Fu || L.av_preview_dir != AV_DIR_DOWN) {
        printf("AVATAR SPIN FAIL: seen_dirs=0x%X final=%u\n", seen_dirs, L.av_preview_dir);
        fails++;
    }

    /* Customize avatar with clear >=50x50 Value Bar + Visual 2-Page Parts Picker */
    tap(191, 108, 0.10); /* Right > -> SO. ASIAN */
    tap(191, 108, 0.10); /* Right > -> BLACK preset */
    tap(61, 163, 0.10);  /* PARTS -> Visual Parts Picker Page 1 (SKIN, HAIR, H.COL, HAT, OUTFIT) */
    snap("02_avatar_parts_p1");
    tap(81, 173, 0.10);  /* MORE > -> Visual Parts Picker Page 2 (BODY, GENDER, AGE, PRESET, NAME) */
    snap("02b_avatar_parts_p2");
    tap(183, 119, 0.10); /* NAME tile -> opens MODE_NAME_KEYB directly! */
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=NAME_KEYB")) {
        printf("AVATAR NAME KEYB FAIL: %s\n", st);
        fails++;
    }
    tap(166, 178, 0.10); /* BACK -> returns cleanly to MODE_AVATAR preview */
    tap(116, 108, 0.10); /* Tap center Trait Card -> opens Parts Picker Page 1 */
    tap(77, 65, 0.10);   /* Tap SKIN tile -> selects SKIN TONE directly! */
    tap(191, 108, 0.10); /* Right > -> EBONY swatch */
    snap("02c_avatar_skin_swatch");

    /* Verify RND randomizes look WITHOUT erasing player's name */
    uint32_t dna_before_rnd = cart_avatar_pack(&L.av_edit);
    tap(171, 163, 0.10); /* RND */
    if (strcmp(L.av_edit.name, "PLAYER1") != 0 || cart_avatar_pack(&L.av_edit) == dna_before_rnd) {
        printf("AVATAR RND FAIL: name='%s' dna=%08X\n", L.av_edit.name, cart_avatar_pack(&L.av_edit));
        fails++;
    }
    /* Restore BLACK + EBONY for crisp preview consistency */
    cart_avatar_apply_demo(&L.av_edit, AV_DEMO_BLACK);
    L.av_edit.skin = AV_SKIN_EBONY;
    L.av_edit.outfit = AV_OUTFIT_RED;
    L.av_edit.accessory = AV_ACC_PARK_EARS;

    int saves_before = host_avatar_saves;
    tap(116, 163, 1.8); /* SAVE -> enters pure HUD-free Arcade Room! */
    lib_status(st, sizeof(st));
    printf("STATE2 (pure HUD-free arcade): %s\n", st);
    if (!strstr(st, "mode=PARK") || host_avatar_saves <= saves_before) fails++;
    snap("03_pure_arcade_no_hud");

    /* Host a 10P room and inject 9 live diverse peers around spawn (spawn-relative PARK_COORD_ORIGIN!) */
    lib_park_host();
    char host_code[PARK_CODE_LEN];
    cart_parkcode_encode(pub_ip, PARK_MODE_HYBRID, host_code);
    uint16_t rid = cart_parkcode_room_id(host_code);
    inject_9_remote_players(rid, PARK_COORD_ORIGIN, PARK_COORD_ORIGIN);
    step_time(0.35);
    lib_status(st, sizeof(st));
    printf("STATE3 (arcade w/ 9 peers): %s\n", st);
    if (!strstr(st, "near=9")) fails++;
    /* Test non-power BOOT button Push-to-Talk + incoming peer voice speech bubble popup! */
    lib_post_simple(EV_BOOT_DOWN, 0, 0);
    step_time(0.45);
    if (!host_ptt_recording || !L.ptt_active) { printf("PTT START FAIL!\n"); fails++; }
    lib_on_voice_msg(0x5001u, "MAYA", 1.5f); /* Peer MAYA sends voice -> auto-play speech bubble! */
    step_time(0.05);
    snap("04_arcade_crowd_no_hud");
    int ptt_before = host_ptt_sends;
    lib_post_simple(EV_BOOT_UP, 0, 0);
    step_time(0.15);
    if (host_ptt_recording || host_ptt_sends != ptt_before + 1) { printf("PTT SEND FAIL!\n"); fails++; }
    printf("PTT WALKIE-TALKIE OK: BOOT hold recorded & sent (#%d) + MAYA speech bubble popped!\n", host_ptt_sends);

    /* Verify Receiving Avatar Head "▶ REPLAY" Button -> REPLAY / DELETE Menu! */
    step_time(1.0); /* let local "SENT!" fade so "▶ REPLAY" button shines on receiving avatar's head */
    if (!L.voice_has_saved) { printf("FAIL: expected voice_has_saved after MAYA voice!\n"); fails++; }
    /* Tap "▶ REPLAY" button floating right above receiving avatar's head (116, 72) -> opens MODE_VOICE_MENU! */
    tap(116, 72, 0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=VOICE_MENU")) { printf("VOICE MENU OPEN FAIL: %s\n", st); fails++; }
    /* Tap REPLAY (75, 105) -> replays MAYA's clip & returns to Arcade Room with Replay button preserved! */
    int rep0 = host_voice_replays;
    tap(75, 105, 0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=PARK") || host_voice_replays != rep0 + 1 || !L.voice_has_saved || L.voice_rx_t <= 0.0f) {
        printf("VOICE REPLAY FAIL: %s rep=%d saved=%d rx_t=%.2f\n", st, host_voice_replays, (int)L.voice_has_saved, L.voice_rx_t);
        fails++;
    }
    /* Tap Replay Button again (116, 72) -> tap DELETE (157, 105) -> deletes message & clears Replay button! */
    int del0 = host_voice_deletes;
    tap(116, 72, 0.15);
    if (L.mode != MODE_VOICE_MENU) { printf("VOICE MENU REOPEN FAIL!\n"); fails++; }
    tap(157, 105, 0.25);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=PARK") || host_voice_deletes != del0 + 1 || L.voice_has_saved) {
        printf("VOICE DELETE FAIL: %s del=%d saved=%d\n", st, host_voice_deletes, (int)L.voice_has_saved);
        fails++;
    }
    step_time(1.1); /* let VOICE DELETED banner fade before taking Quick Menu snap */
    printf("VOICE REPLAY/DELETE MENU OK: head button -> VOICE_MENU -> replay (#%d) -> delete (#%d)!\n",
           host_voice_replays, host_voice_deletes);

    /* Tap own big 48x60 Avatar head right at watch center (116, 116) -> opens >=50x50 Quick Menu (MODE_MENU)! */
    tap(116, 116, 0.25);
    lib_status(st, sizeof(st));
    printf("STATE4 (big Quick Menu): %s\n", st);
    if (!strstr(st, "mode=MENU")) fails++;
    snap("05_big_quick_menu");

    /* From Quick Menu tap giant 74x52 PARTY button (x=157, y=68) -> ParkLink 10P Hub! */
    tap(157, 68, 0.25);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=PARTY")) fails++;
    snap("06_parklink_10p");

    /* Join nearby -> 10/10 players -> return to Arcade Room */
    tap(72, 152, 1.9);
    lib_status(st, sizeof(st));
    printf("STATE5 (joined 10/10): %s\n", st);
    if (!strstr(st, "park=10/10")) fails++;
    tap(166, 181, 0.2); /* BACK -> MODE_PARK */

    /* --- ZERO-REFLASH AUTO-EXPANDING ARCADE TEST: dynamically receive 28 games mid-session! --- */
    push_auto_expanded_28_games();
    step_time(0.35);
    lib_status(st, sizeof(st));
    printf("STATE6 (auto-expanded 28 games 6x5): %s\n", st);
    if (!strstr(st, "games=28(6x5)")) fails++;
    snap("07_new_game_banner");
    step_time(2.2); /* let NEW GAME! banner fade */
    snap("08_expanded_arcade_28");

    /* Open Quick Menu via tapping own avatar head (116, 116) -> tap MAP (75, 126) -> inspect 28-game dynamic map! */
    tap(116, 116, 0.2);
    if (!strstr((lib_status(st, sizeof(st)), st), "mode=MENU")) fails++;
    tap(75, 126, 0.25);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=MAP")) fails++;
    snap("09_auto_expanded_map_28");

    /* Tap a cabinet dot in NW Quest Alley on the dynamic map -> warps cleanly to cabinet mat! */
    tap(100, 74, 1.6);
    lib_status(st, sizeof(st));
    printf("STATE7 (warped on 28-game map): %s\n", st);
    if (!strstr(st, "mode=PARK")) fails++;
    snap("10_warped_to_cabinet");

    /* Directly tap the cabinet right above our avatar's head (x=116, y=70) -> opens MODE_CONFIRM! */
    tap(116, 70, 0.25);
    lib_status(st, sizeof(st));
    printf("STATE8 (tapped cabinet -> CONFIRM): %s\n", st);
    if (!strstr(st, "mode=CONFIRM")) fails++;
    snap("11_cabinet_confirm");

    /* Return to Arcade Room -> Single-press PWR -> syncs & opens Classic Library Shelf (28 games scrollbar!) */
    tap(116, 170, 0.15); /* Confirm -> Park */
    int syncs_before_pwr = host_sync_count;
    lib_post_simple(EV_PWR_TAP, 0, 0); step_time(0.3);
    lib_status(st, sizeof(st));
    printf("STATE9 (PWR tap -> Classic Shelf 28 games): %s\n", st);
    if (!strstr(st, "mode=SHELF") || host_sync_count <= syncs_before_pwr) fails++;
    snap("12_shelf_28_games");

    /* Step Shelf to index 8 (STAR QUEST — procedural CRT art) and index 9 (NEON PONG — server icon16)! */
    while (!strstr((lib_status(st, sizeof(st)), st), "cur=8:")) {
        tap(200, 100, 0.12);
    }
    step_time(0.35);
    snap("13_new_game_procedural_art");
    tap(200, 100, 0.45); /* cur=9: NEON PONG with custom server-sent icon16! */
    snap("14_new_game_server_icon16");

    /* Test Shelf SWIPE gesture (even a short 26px swipe without fast release velocity must advance!) */
    {
        int before_cur = L.cur;
        lib_ev_t ev = {.type = EV_TOUCH_DOWN, .x = 140, .y = 95};
        lib_post(&ev); step_time(0.04);
        ev.type = EV_TOUCH_MOVE; ev.x = 124; lib_post(&ev); step_time(0.04);
        ev.type = EV_TOUCH_MOVE; ev.x = 112; lib_post(&ev); step_time(0.04);
        ev.type = EV_TOUCH_MOVE; ev.x = 112; lib_post(&ev); step_time(0.04); /* finger slowed to 0 vel on lift! */
        ev.type = EV_TOUCH_UP;   ev.x = 112; lib_post(&ev); step_time(0.25);
        if (L.cur != before_cur + 1) {
            printf("SHELF SWIPE FAIL: expected cur=%d got cur=%d\n", before_cur + 1, L.cur);
            fails++;
        }
        /* Test Master Volume button right in PWR Library (116, 182): MAX(4)->HI(3)->MED(2)->LOW(1)->MUTE(0)->MAX(4)! */
        if (L.sound != 4) { printf("EXPECTED DEFAULT VOL MAX(4), got %u\n", L.sound); fails++; }
        tap(116, 182, 0.10); if (L.sound != 3) fails++;
        tap(116, 182, 0.10); if (L.sound != 2) fails++;
        tap(116, 182, 0.10); if (L.sound != 1) fails++;
        tap(116, 182, 0.10); if (L.sound != 0) fails++;
        tap(116, 182, 0.10); if (L.sound != 4) fails++;
        printf("PWR LIBRARY SWIPE + MASTER VOLUME OK: swiped %d->%d & cycled VOL 4->3->2->1->0->4!\n", before_cur, L.cur);
    }

    /* Test Shelf bottom AVATAR (72, 182) & WIFI (162, 182) buttons directly from PWR Library view! */
    tap(72, 182, 0.15); /* Bottom-left AVATAR -> opens Avatar Studio */
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=AVATAR")) { printf("SHELF AVATAR BTN FAIL: %s\n", st); fails++; }
    tap(116, 163, 0.15); /* SAVE -> back to PARK */
    lib_post_simple(EV_PWR_TAP, 0, 0); step_time(0.25); /* PWR -> back to SHELF */
    tap(162, 182, 0.15); /* Bottom-right WIFI -> opens Wi-Fi Settings */
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI")) { printf("SHELF WIFI BTN FAIL: %s\n", st); fails++; }
    tap(116, 174, 0.15); /* BACK -> returns to SHELF */
    lib_post_simple(EV_PWR_TAP, 0, 0); step_time(0.25); /* PWR tap 2 -> back to Arcade! */
    lib_status(st, sizeof(st));
    printf("STATE10 (PWR tap 2 -> back to Arcade): %s\n", st);
    if (!strstr(st, "mode=PARK")) fails++;

    /* Open Quick Menu -> tap giant 74x52 WIFI button (x=157, y=126) -> verify Wi-Fi works! */
    tap(116, 116, 0.2);  /* own avatar head at center -> MENU */
    tap(157, 126, 0.2); /* WIFI */
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI")) fails++;
    snap("15_wifi_from_menu");

    /* Open Wi-Fi scan */
    tap(116, 70, 0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI_SCAN")) fails++;
    snap("16_wifi_scan");

    /* Return to Arcade Room and verify default-ON gyro character movement! */
    tap(166, 180, 0.15); /* WIFI_SCAN -> WIFI */
    tap(116, 162, 0.20); /* WIFI -> PARK */
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=PARK") || !strstr(st, "gyro=ON")) { printf("FAIL: expected mode=PARK gyro=ON! got: %s\n", st); fails++; }
    lib_motion_t m_flat = {.gx = 0.0f, .gy = 0.25f, .gz = 0.96f, .valid = true};
    lib_on_motion(&m_flat);
    lib_gyro_level();
    step_time(0.25);
    /* Remember position before tilt, then tilt RIGHT (+0.32 gx) and confirm character walks right! */
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    lib_status(st, sizeof(st));
    {
        const char *p = strstr(st, "pos=");
        if (p) sscanf(p, "pos=%d,%d", &x0, &y0);
    }
    lib_motion_t m_right = {.gx = 0.34f, .gy = 0.25f, .gz = 0.90f, .valid = true};
    lib_on_motion(&m_right);
    step_time(0.45);
    lib_status(st, sizeof(st));
    {
        const char *p = strstr(st, "pos=");
        if (p) sscanf(p, "pos=%d,%d", &x1, &y1);
    }
    printf("GYRO MOVE TEST: flat=(%d,%d) -> tilt-right=(%d,%d)\n", x0, y0, x1, y1);
    if (x1 <= x0 + 10) { printf("FAIL: gyro tilt right did not move character!\n"); fails++; }

    /* Also verify 3D upright-wrist pitch sensitivity (held at ~80 deg upright, tilting UP moves -Y!) */
    lib_motion_t m_up80 = {.gx = 0.0f, .gy = -0.98f, .gz = 0.20f, .valid = true};
    lib_on_motion(&m_up80);
    lib_gyro_level();
    step_time(0.25);
    int ux0 = 0, uy0 = 0, ux1 = 0, uy1 = 0;
    lib_status(st, sizeof(st));
    {
        const char *p = strstr(st, "pos=");
        if (p) sscanf(p, "pos=%d,%d", &ux0, &uy0);
    }
    lib_motion_t m_pitch_up = {.gx = 0.0f, .gy = -0.999f, .gz = -0.052f, .valid = true};
    lib_on_motion(&m_pitch_up);
    step_time(0.45);
    lib_status(st, sizeof(st));
    {
        const char *p = strstr(st, "pos=");
        if (p) sscanf(p, "pos=%d,%d", &ux1, &uy1);
    }
    printf("GYRO UPRIGHT 80deg TEST: neutral=(%d,%d) -> pitch-up=(%d,%d)\n", ux0, uy0, ux1, uy1);
    if (uy1 >= uy0 - 8) { printf("FAIL: upright 80deg pitch-up did not move character up!\n"); fails++; }

    /* Verify TAP-TO-WALK works AND resets neutral gyro location (especially forward/back pitch!) */
    /* Hold watch pitched 45 deg forward/back (gy=+0.71, gz=+0.71) relative to old 80 deg neutral,
     * then tap floor to the right (x=156, y=116):
     *   1) Neutral (gx0, gy0, gz0) MUST reset to (0.0, 0.71, 0.71) after tap settle
     *   2) Character MUST walk to tapped point and STAY STILL afterward (no forward/back drift!)
     *   3) Tilting forward/back from that new tapped neutral MUST walk UP / DOWN cleanly! */
    lib_motion_t m_hand45 = {.gx = 0.0f, .gy = 0.707f, .gz = 0.707f, .valid = true};
    lib_on_motion(&m_hand45);
    tap(156, 116, 0.75); /* tap right on open floor -> walks right AND resets gyro neutral to 45 deg! */
    float ngx0 = 0, ngy0 = 0, ngz0 = 0;
    lib_gyro_get_neutral(&ngx0, &ngy0, &ngz0);
    int tx1 = 0, ty1 = 0, tx2 = 0, ty2 = 0;
    lib_status(st, sizeof(st));
    { const char *p = strstr(st, "pos="); if (p) sscanf(p, "pos=%d,%d", &tx1, &ty1); }
    step_time(0.5); /* hold still at 45 deg -> must NOT drift forward or back! */
    lib_status(st, sizeof(st));
    { const char *p = strstr(st, "pos="); if (p) sscanf(p, "pos=%d,%d", &tx2, &ty2); }
    printf("TAP+RELEVEL TEST: neutral=(%.2f,%.2f,%.2f) after_tap=(%d,%d) hold_still=(%d,%d)\n",
           ngx0, ngy0, ngz0, tx1, ty1, tx2, ty2);
    if (ngy0 < 0.65f || ngz0 < 0.65f) { printf("FAIL: tap did not reset forward/back gyro neutral!\n"); fails++; }
    if (tx1 <= ux1 + 12) { printf("FAIL: tap-to-walk did not move character to tapped point!\n"); fails++; }
    if (abs(tx2 - tx1) > 1 || abs(ty2 - ty1) > 1) { printf("FAIL: drifted after tap relevel!\n"); fails++; }

    /* Now tilt BACK (+22 deg from 45 deg -> 67 deg: gy=0.92, gz=0.39) -> must walk DOWN (+Y)! */
    lib_motion_t m_back67 = {.gx = 0.0f, .gy = 0.920f, .gz = 0.391f, .valid = true};
    lib_on_motion(&m_back67);
    step_time(0.45);
    int bx = 0, by = 0;
    lib_status(st, sizeof(st));
    { const char *p = strstr(st, "pos="); if (p) sscanf(p, "pos=%d,%d", &bx, &by); }
    /* Now tilt FORWARD (-22 deg from 45 deg -> 23 deg: gy=0.39, gz=0.92) -> must walk UP (-Y)! */
    lib_motion_t m_fwd23 = {.gx = 0.0f, .gy = 0.391f, .gz = 0.920f, .valid = true};
    lib_on_motion(&m_fwd23);
    step_time(0.45);
    int fx = 0, fy = 0;
    lib_status(st, sizeof(st));
    { const char *p = strstr(st, "pos="); if (p) sscanf(p, "pos=%d,%d", &fx, &fy); }
    printf("PITCH BACK/FWD TEST: start_y=%d -> tilt_back=%d -> tilt_fwd=%d\n", ty2, by, fy);
    if (by <= ty2 + 12 || fy >= by - 12) { printf("FAIL: forward/back pitch after tap relevel failed!\n"); fails++; }

    lib_on_motion(&m_flat);
    lib_gyro_level();
    step_time(0.1);

    int po0 = host_poweroff_count;
    lib_post_simple(EV_PWR_HOLD, 0, 0); step_time(0.15);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=DARK") || host_poweroff_count != po0 + 1) fails++;
    lib_post_simple(EV_PWR_TAP, 0, 0); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=SHELF")) fails++;

    write_sheet("out/01_cartridge_library.png", 4);

    /* Verify all 12 Dog & Cat avatar breeds: DNA pack/unpack round-trip + full 12-breed Avatar Studio contact sheet! */
    s_nsnaps = 0;
    lib_post_simple(EV_OPEN_MODE, MODE_AVATAR, 0);
    step_time(0.2);
    L.av_cat = AV_TR_DEMO;
    L.av_sub = 0;
    L.av_preview_dir = AV_DIR_DOWN;
    for (int b = 0; b < AV_PET_COUNT; b++) {
        cart_avatar_t pet = L.av_edit;
        cart_avatar_apply_pet(&pet, (uint8_t)b);
        uint32_t dna = cart_avatar_pack(&pet);
        cart_avatar_t dec;
        memset(&dec, 0, sizeof(dec));
        cart_avatar_unpack(dna, &dec);
        if (!cart_avatar_is_pet(&dec) || dec.hair_style != (uint8_t)b ||
            dec.hair_color != pet.hair_color || dec.outfit != pet.outfit) {
            printf("FAIL: pet breed %d DNA roundtrip mismatch!\n", b);
            fails++;
        }
        snprintf(pet.name, sizeof(pet.name), "%s", cart_av_pet_label((uint8_t)b));
        L.av_edit = pet;
        step_time(0.05);
        snap(cart_av_pet_label((uint8_t)b));
    }
    write_sheet("out/dogs_and_cats.png", 4);
    printf("DOGS & CATS AVATAR OK: verified all %d breeds (6 dogs + 6 cats) DNA roundtrip & raster!\n", AV_PET_COUNT);

    /* Verify Arcade OS Wi-Fi Self-Update flow (v2.1.0 -> v2.2.0):
     * 1) Catalog advertises newer lib_ver -> badge appears in Shelf + Wi-Fi screen
     * 2) Tapping top-right OS V2.2.0! pill opens MODE_OS_UPDATE confirm screen
     * 3) Tapping UPDATE OS NOW triggers plat_net_install_os() and renders OS emblem + progress bar */
    {
        extern int host_os_updates;
        extern void host_set_os_version(const char *ver);
        s_nsnaps = 0;
        host_set_os_version("2.1.0");
        lib_post_simple(EV_OPEN_MODE, MODE_SHELF, 0);
        step_time(0.2);

        lib_os_update_t upd = {
            .available = true,
            .ver = "2.2.0",
            .size = 1326080,
            .sha256 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
            .bin_path = "/api/games/library.bin",
        };
        lib_on_os_update(&upd);
        step_time(3.2); /* let transient banner settle so shelf OS pill is clearly visible */
        lib_status(st, sizeof(st));
        if (!lib_has_os_update() || !strstr(st, "osupd=v2.2.0")) {
            printf("FAIL: expected osupd=v2.2.0, got: %s\n", st);
            fails++;
        }
        snap("01_shelf_os_badge");

        /* Check Wi-Fi screen shows [OS V2.2.0!] button */
        tap(166, 180, 0.2);
        lib_status(st, sizeof(st));
        if (!strstr(st, "mode=WIFI")) { printf("FAIL: expected mode=WIFI, got: %s\n", st); fails++; }
        snap("02_wifi_os_btn");

        /* Tap [OS V2.2.0!] in Wi-Fi screen -> MODE_OS_UPDATE */
        tap(86, 160, 0.2);
        lib_status(st, sizeof(st));
        if (!strstr(st, "mode=OS_UPDATE")) { printf("FAIL: expected mode=OS_UPDATE, got: %s\n", st); fails++; }
        snap("03_os_upd_confirm");

        /* Tap [UPDATE OS NOW] -> MODE_INSTALL with Arcade OS emblem */
        int u0 = host_os_updates;
        tap(116, 102, 0.25);
        lib_status(st, sizeof(st));
        if (!strstr(st, "mode=INSTALL") || host_os_updates != u0 + 1) {
            printf("FAIL: OS update install did not start! host_os_updates=%d st=%s\n", host_os_updates, st);
            fails++;
        }
        snap("04_os_upd_progress");
        write_sheet("out/os_update_ui.png", 4);
        printf("ARCADE OS WIFI SELF-UPDATE UI OK: v2.1.0 -> v2.2.0 (shelf badge + wifi btn + confirm + progress)\n");
    }

    /* Verify Wi-Fi Password Keyboard direct 1-tap [LOW] [CAP] [123] [SYM] tabs & symbol typing! */
    {
        s_nsnaps = 0;
        L.mode = MODE_KEYB;
        snprintf(L.kb_ssid, sizeof(L.kb_ssid), "HOME-WIFI");
        L.kb_pass[0] = '\0';
        L.kb_len = 0;
        L.kb_page = 0;
        step_time(0.1);
        /* Type 'a' (LOW col 0 row 0) */
        tap(38, 83, 0.1);
        snap("01_keyb_low");
        /* Tap [CAP] tab -> type 'B' (col 1 row 0) */
        tap(92, 60, 0.1);
        tap(64, 83, 0.1);
        snap("02_keyb_cap");
        /* Tap [123] tab -> type '1' (col 0 row 0) and '!' (col 3 row 1) */
        tap(137, 60, 0.1);
        tap(38, 83, 0.1);
        tap(116, 106, 0.1);
        snap("03_keyb_123");
        /* Tap [SYM] tab -> type '~' (col 0 row 0) and '[' (col 0 row 1) */
        tap(182, 60, 0.1);
        tap(38, 83, 0.1);
        tap(38, 106, 0.1);
        snap("04_keyb_sym");
        write_sheet("out/keyb_4tabs.png", 4);
        if (strcmp(L.kb_pass, "aB1!~[") != 0) {
            printf("FAIL: Wi-Fi keyboard expected 'aB1!~[', got '%s'\n", L.kb_pass);
            fails++;
        } else {
            printf("WIFI KEYBOARD 4-TAB OK: typed '%s' via direct [LOW][CAP][123][SYM] tabs!\n", L.kb_pass);
        }
    }

    /* Generate dedicated 4-direction + walk anime turnaround sheet (KENJI, MEI, SHIBA, TABBY)
     * zoomed 3x (144x180 per cell) so every single Front, Back, Left, Left-Walk & Right pixel can be inspected! */
    {
        cart_avatar_t chars[4];
        for (int i = 0; i < 4; i++) cart_avatar_default(&chars[i]);
        /* 0: KENJI (East Asian Male, spiky black hair, blue bomber jacket) */
        chars[0].demo = AV_DEMO_EAST_ASIAN; chars[0].gender = AV_GEN_MASC; chars[0].skin = AV_SKIN_PEACH;
        chars[0].hair_style = AV_HAIR_SPIKY; chars[0].hair_color = AV_HCOL_BLACK; chars[0].body = AV_BODY_AVERAGE;
        chars[0].age = AV_AGE_ADULT; chars[0].outfit = AV_OUTFIT_BLUE; chars[0].accessory = AV_ACC_NONE;
        /* 1: MEI (East Asian Female, long black hair, pink bow, pink pleated tunic) */
        chars[1].demo = AV_DEMO_EAST_ASIAN; chars[1].gender = AV_GEN_FEM; chars[1].skin = AV_SKIN_PEACH;
        chars[1].hair_style = AV_HAIR_LONG; chars[1].hair_color = AV_HCOL_BLACK; chars[1].body = AV_BODY_SLIM;
        chars[1].age = AV_AGE_ADULT; chars[1].outfit = AV_OUTFIT_PINK; chars[1].accessory = AV_ACC_BOW;
        /* 2: SHIBA */
        cart_avatar_apply_pet(&chars[2], AV_PET_SHIBA);
        /* 3: TABBY */
        cart_avatar_apply_pet(&chars[3], AV_PET_TABBY);

        static const uint8_t DIRS[5] = {AV_DIR_DOWN, AV_DIR_UP, AV_DIR_LEFT, AV_DIR_LEFT, AV_DIR_RIGHT};
        static const uint8_t WPHS[5] = {0, 0, 0, 1, 0};
        const int S = 3, CW = CART_AVATAR_W * S, CH = CART_AVATAR_H * S, PAD = 12;
        int img_w = 5 * (CW + PAD) + PAD;
        int img_h = 4 * (CH + PAD) + PAD;
        uint8_t *rgb = calloc((size_t)img_w * (size_t)img_h * 3, 1);
        for (int p = 0; p < img_w * img_h; p++) {
            rgb[p * 3 + 0] = 16; rgb[p * 3 + 1] = 20; rgb[p * 3 + 2] = 36;
        }
        uint8_t grid[CART_AVATAR_H][CART_AVATAR_W];
        for (int r = 0; r < 4; r++) {
            uint16_t lut[AV_PX_COUNT];
            for (int t = 1; t < AV_PX_COUNT; t++) lut[t] = cart_av_token_rgb565(&chars[r], (uint8_t)t);
            for (int c = 0; c < 5; c++) {
                cart_avatar_raster(&chars[r], DIRS[c], WPHS[c], grid);
                int ox = PAD + c * (CW + PAD);
                int oy = PAD + r * (CH + PAD);
                for (int gy = 0; gy < CART_AVATAR_H; gy++) {
                    for (int gx = 0; gx < CART_AVATAR_W; gx++) {
                        uint8_t tok = grid[gy][gx];
                        if (tok == AV_PX_NONE) continue;
                        uint16_t v = lut[tok];
                        uint8_t rr = (uint8_t)(((v >> 11) & 31) * 255 / 31);
                        uint8_t gg = (uint8_t)(((v >> 5)  & 63) * 255 / 63);
                        uint8_t bb = (uint8_t)((v & 31) * 255 / 31);
                        for (int sy = 0; sy < S; sy++) {
                            for (int sx = 0; sx < S; sx++) {
                                int px = ox + gx * S + sx;
                                int py = oy + gy * S + sy;
                                size_t idx = ((size_t)py * (size_t)img_w + (size_t)px) * 3;
                                rgb[idx + 0] = rr; rgb[idx + 1] = gg; rgb[idx + 2] = bb;
                            }
                        }
                    }
                }
            }
        }
        png_write("out/anime_turnaround.png", rgb, img_w, img_h);
        free(rgb);
        printf("ANIME 4-DIR TURNAROUND SHEET OK -> out/anime_turnaround.png (%dx%d)\n", img_w, img_h);
    }

    /* Verify Arcade 5-Minute Low Power Mode (dims at 300s idle, Wi-Fi stays ON, wakes on audio/tap/PWR/wrist!) */
    {
        lib_ev_t open_park = {.type = EV_OPEN_MODE, .a = MODE_PARK};
        lib_post(&open_park);
        step_time(0.2);
        lib_net_status_t st_on = L.net;
        st_on.wifi = WIFI_CONNECTED;
        snprintf(st_on.ssid, sizeof(st_on.ssid), "RAUSGL");
        snprintf(st_on.ip, sizeof(st_on.ip), "192.168.6.206");
        lib_on_net_status(&st_on);
        step_time(0.2);

        s_nsnaps = 0;
        snap("01_arcade_awake");

        /* 295 seconds idle -> still awake */
        step_time(295.0);
        if (lib_is_low_power() || lib_brightness() != 0xD8 || lib_frame_ms() != 33) {
            printf("FAIL: entered low power too early (lp=%d bright=%u ms=%d idle=%.1f)\n",
                   (int)lib_is_low_power(), (unsigned)lib_brightness(), lib_frame_ms(), L.idle_t);
            fails++;
        }

        /* 6 more seconds (total 301s >= 300s = 5 min) -> enters Low Power Mode, Wi-Fi still ONLINE! */
        step_time(6.0);
        if (!lib_is_low_power() || lib_brightness() != 0x16 || lib_frame_ms() != 250 ||
            L.net.wifi != WIFI_CONNECTED) {
            printf("FAIL: did not enter Arcade Low Power Mode at 5 min (lp=%d bright=%u ms=%d wifi=%d idle=%.1f)\n",
                   (int)lib_is_low_power(), (unsigned)lib_brightness(), lib_frame_ms(), (int)L.net.wifi, L.idle_t);
            fails++;
        }
        snap("02_low_power_dim");

        /* Incoming Wi-Fi/BLE audio immediately wakes the watch and shows glowing speech bubble! */
        lib_on_voice_msg(0x2222, "MEI", 2.4f);
        step_time(0.2);
        if (lib_is_low_power() || lib_brightness() != 0xD8 || lib_frame_ms() != 33 || L.voice_rx_t <= 0.0f) {
            printf("FAIL: incoming audio did not wake Low Power Mode (lp=%d bright=%u ms=%d rx=%.2f)\n",
                   (int)lib_is_low_power(), (unsigned)lib_brightness(), lib_frame_ms(), L.voice_rx_t);
            fails++;
        }
        snap("03_audio_wake");

        /* Let voice finish, idle another 301s -> dims again; first tap wakes cleanly without leaving MODE_PARK! */
        step_time(5.0);
        step_time(301.0);
        if (!lib_is_low_power()) {
            printf("FAIL: did not re-enter Low Power Mode after second 5 min idle\n");
            fails++;
        }
        tap(LC, LC, 0.1);
        if (lib_is_low_power() || L.mode != MODE_PARK || lib_brightness() != 0xD8) {
            printf("FAIL: wake tap did not cleanly wake in MODE_PARK (lp=%d mode=%d bright=%u)\n",
                   (int)lib_is_low_power(), (int)L.mode, (unsigned)lib_brightness());
            fails++;
        }

        /* Verify wrist flick (>130 deg/s) also wakes cleanly */
        lib_set_low_power(true);
        step_time(0.1);
        lib_motion_t flick = {.gx = 0.0f, .gy = 0.0f, .gz = 1.0f, .wx = 95.0f, .wy = 60.0f, .wz = 10.0f, .valid = true};
        lib_on_motion(&flick);
        step_time(0.1);
        if (lib_is_low_power()) {
            printf("FAIL: deliberate wrist flick did not wake Low Power Mode\n");
            fails++;
        }

        write_sheet("out/low_power_arcade.png", 3);
        printf("ARCADE 5-MIN LOW POWER MODE OK: dim@300s (bright=22, 4fps, Wi-Fi ON) + instant audio/tap/wrist wake!\n");
    }

    printf("PURE ARCADE OS SIM: %d failures\n", fails);
    return fails ? 1 : 0;
}

// PC simulator & visual contact-sheet generator for Retro Cartridge Library OS.
#include "lib.h"
#include "gfx.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double host_t = 0.0;
extern bool host_play_called;
extern bool host_installing;
extern lib_game_t host_inst_game;

#define MAX_SNAPS 16
static uint8_t s_snaps[MAX_SNAPS][LW * LH];
static char    s_names[MAX_SNAPS][32];
static int     s_nsnaps = 0;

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

static void render_frame(uint8_t *out)
{
    memset(out, 0, LW * LH);
    lib_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        uint8_t band[LWP * TILE];
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        lib_draw(&B);
        for (int y = y0; y < y1; y++)
            memcpy(out + y * LW, band + (y - y0) * LWP, LW);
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
    int pad = 6;
    int cw = LW + pad, ch = LH + pad;
    int W = cols * cw + pad, H = rows * ch + pad;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    for (int i = 0; i < s_nsnaps; i++) {
        int gx = (i % cols) * cw + pad;
        int gy = (i / cols) * ch + pad;
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c = gfx_palette[s_snaps[i][y * LW + x]];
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

static void seed_mock_catalog(void)
{
    lib_game_t g[5];
    memset(g, 0, sizeof(g));

    snprintf(g[0].id, sizeof(g[0].id), "monvale");
    snprintf(g[0].name, sizeof(g[0].name), "MONSTER VALE");
    snprintf(g[0].genre, sizeof(g[0].genre), "RPG 1-2P BLE");
    snprintf(g[0].ver, sizeof(g[0].ver), "2.0.0");
    g[0].size = 658816; g[0].shell = 0; g[0].icon = 0;
    snprintf(g[0].notes[0], 26, "64 BIT-PACKED MONS");
    snprintf(g[0].notes[1], 26, "BOOT ENCYCLOPEDIA");
    snprintf(g[0].notes[2], 26, "WORLD MAP & MENU");
    snprintf(g[0].notes[3], 26, "1-TAP 2P BET PVP");
    g[0].note_n = 4;

    snprintf(g[1].id, sizeof(g[1].id), "minigp");
    snprintf(g[1].name, sizeof(g[1].name), "MINI GP");
    snprintf(g[1].genre, sizeof(g[1].genre), "RACER 1-2P BLE");
    snprintf(g[1].ver, sizeof(g[1].ver), "1.1.0");
    g[1].size = 676864; g[1].shell = 1; g[1].icon = 1;
    snprintf(g[1].notes[0], 26, "GYRO STEER DEFAULT");
    snprintf(g[1].notes[1], 26, "5 KARTS 4 TRACKS");
    snprintf(g[1].notes[2], 26, "LIBRARY MENU LINK");
    g[1].note_n = 3;

    snprintf(g[2].id, sizeof(g[2].id), "ringroad");
    snprintf(g[2].name, sizeof(g[2].name), "RING ROAD");
    snprintf(g[2].genre, sizeof(g[2].genre), "CITY 1-2P BLE");
    snprintf(g[2].ver, sizeof(g[2].ver), "1.4.0");
    g[2].size = 712704; g[2].shell = 2; g[2].icon = 2;
    snprintf(g[2].notes[0], 26, "OPEN CITY HEISTS");
    snprintf(g[2].notes[1], 26, "2P ROAM & RACES");
    snprintf(g[2].notes[2], 26, "BOOT+PWR LIBRARY");
    g[2].note_n = 3;

    snprintf(g[3].id, sizeof(g[3].id), "lamplight");
    snprintf(g[3].name, sizeof(g[3].name), "LAMPLIGHT");
    snprintf(g[3].genre, sizeof(g[3].genre), "JRPG 1-2P BLE");
    snprintf(g[3].ver, sizeof(g[3].ver), "1.2.0");
    g[3].size = 721920; g[3].shell = 3; g[3].icon = 3;
    snprintf(g[3].notes[0], 26, "3 GREAT LAMPS");
    snprintf(g[3].notes[1], 26, "2P CO-OP BATTLE");
    snprintf(g[3].notes[2], 26, "RETRO CART READY");
    g[3].note_n = 3;

    snprintf(g[4].id, sizeof(g[4].id), "chomp");
    snprintf(g[4].name, sizeof(g[4].name), "CHOMP PET");
    snprintf(g[4].genre, sizeof(g[4].genre), "PET 1P VOICE");
    snprintf(g[4].ver, sizeof(g[4].ver), "1.3.0");
    g[4].size = 729088; g[4].shell = 4; g[4].icon = 4;
    snprintf(g[4].notes[0], 26, "20 NEW ANTICS");
    snprintf(g[4].notes[1], 26, "HELPFUL CLUE CHAT");
    snprintf(g[4].notes[2], 26, "MULTINET7 VOICE");
    g[4].note_n = 3;

    lib_slot_t sl = {.valid = true, .slot = 0};
    snprintf(sl.id, sizeof(sl.id), "monvale");
    snprintf(sl.ver, sizeof(sl.ver), "1.9.0"); /* Older than 2.0.0 so NEW!/UPD! badge shows! */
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

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    lib_init();
    seed_mock_catalog();
    step_time(0.2);

    int fails = 0;
    char st[320];

    /* 1. Clean button-free Shelf with UPDATE! badge + SAVED DATA on Monster Vale */
    lib_status(st, sizeof(st));
    printf("STATE1: %s\n", st);
    if (!strstr(st, "mode=SHELF") || !strstr(st, "games=5") || !strstr(st, "save=1")) fails++;
    snap("01_shelf_clean");

    /* 2. Tap centered Monster Vale -> opens CONFIRM prompt (UPD + KEEP SAVE vs UPD + DEL SAVE) */
    lib_ev_t dn = {.type = EV_TOUCH_DOWN, .x = 77, .y = 62};
    lib_ev_t up = {.type = EV_TOUCH_UP,   .x = 77, .y = 62};
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=CONFIRM")) fails++;
    snap("02_confirm_update_save");

    /* 3. Tap WHAT'S NEW from CONFIRM -> opens INFO screen */
    dn.x = 77; dn.y = 94; up.x = 77; up.y = 94;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=INFO")) fails++;
    snap("03_whats_new");

    /* 4. Back to Shelf (BOOT), scroll to Mini GP (no save) & tap -> INSTALL NOW confirm! */
    lib_post_simple(EV_BOOT_UP, 0, 0); step_time(0.2);
    lib_post_simple(EV_BOOT_UP, 0, 0); step_time(0.45);
    snap("04_shelf_minigp");
    dn.x = 77; dn.y = 62; up.x = 77; up.y = 62;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=CONFIRM") || !strstr(st, "save=0")) fails++;
    snap("05_confirm_install_nosave");

    /* 5. Cancel -> scroll to Chomp (has save!) -> tap -> INST + KEEP SAVE / INST + DEL SAVE */
    dn.x = 77; dn.y = 109; up.x = 77; up.y = 109;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    for (int k = 0; k < 3; k++) { lib_post_simple(EV_BOOT_UP, 0, 0); step_time(0.35); }
    dn.x = 77; dn.y = 62; up.x = 77; up.y = 62;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=CONFIRM") || !strstr(st, "save=1")) fails++;
    snap("06_confirm_install_saved");

    /* 6. Tap INST + DEL SAVE -> wipes Chomp save & begins OTA flashing! */
    dn.x = 77; dn.y = 74; up.x = 77; up.y = 74;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.25);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=INSTALL") || !host_installing || !strstr(st, "save=0")) fails++;
    snap("07_ota_flashing");

    /* 7. Back to Shelf & tap top WIFI pill (y=16) -> opens WIFI & IP menu */
    lib_on_install_progress(INST_ERROR, 0, 729088, "WIFI DROPPED");
    step_time(0.15);
    dn.x = 103; dn.y = 126; up.x = 103; up.y = 126;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.15);
    dn.x = 77; dn.y = 16; up.x = 77; up.y = 16;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI")) fails++;
    snap("08_wifi_menu");

    /* 8. Tap PICK WIFI NET (y=54) -> opens on-device 2.4 GHz Wi-Fi network list! */
    dn.x = 77; dn.y = 54; up.x = 77; up.y = 54;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI_SCAN")) fails++;
    snap("09_wifi_scan");

    /* 9. Tap locked network row 3 (PHONE-HOTSPOT, y=100) -> opens circular touch keyboard! */
    dn.x = 77; dn.y = 100; up.x = 77; up.y = 100;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=KEYB")) fails++;
    /* Type 'h' (col 0, row 1 -> x=20, y=68) and 'i' (col 1, row 1 -> x=39, y=68) */
    dn.x = 20; dn.y = 68; up.x = 20; up.y = 68;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.1);
    dn.x = 39; dn.y = 68; up.x = 39; up.y = 68;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.15);
    snap("10_wifi_keyb");

    /* 10. Tap JOIN (x=78, y=120) -> connects to PHONE-HOTSPOT & returns to Shelf */
    dn.x = 78; dn.y = 120; up.x = 78; up.y = 120;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.25);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=SHELF")) fails++;

    /* 11. Hold PWR -> MODE_WIFI -> Tap PHONE SETUP AP (y=74) -> MODE_AP_SETUP */
    lib_post_simple(EV_PWR_HOLD, 0, 0); step_time(0.15);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI")) fails++;
    dn.x = 77; dn.y = 74; up.x = 77; up.y = 74;
    lib_post(&dn); step_time(0.05); lib_post(&up); step_time(0.2);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=AP_SETUP")) fails++;
    snap("11_ap_setup");

    /* 12. Cancel back to Shelf & touch-hold 1.0s -> also opens WIFI setup */
    lib_post_simple(EV_PWR_HOLD, 0, 0); step_time(0.15);
    dn.x = 77; dn.y = 62; up.x = 77; up.y = 62;
    lib_post(&dn); step_time(1.0); lib_post(&up); step_time(0.1);
    lib_status(st, sizeof(st));
    if (!strstr(st, "mode=WIFI")) fails++;

    write_sheet("out/01_cartridge_library.png", 4);
    printf("LIBRARY SIM: %d failures\n", fails);
    return fails ? 1 : 0;
}

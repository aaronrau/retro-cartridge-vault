// Host simulator platform stubs for Retro Cartridge Library OS.
#include "plat.h"
#include "lib.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern double host_t;
bool host_play_called = false;
bool host_installing = false;
lib_game_t host_inst_game;

void plat_log(const char *fmt, ...)
{
    printf("[%6.2f] ", host_t);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

void plat_sfx(sfx_t s) { (void)s; }
void plat_set_volume_mode(int mode) { (void)mode; }
void plat_lock(void) {}
void plat_unlock(void) {}

void plat_net_sync(void) { plat_log("sync requested"); }

void plat_net_install(const lib_game_t *game)
{
    if (!game) return;
    host_installing = true;
    host_inst_game = *game;
    plat_log("OTA install started: %s v%s", game->id, game->ver);
    lib_on_install_progress(INST_DOWNLOAD, game->size * 68 / 100, game->size, "FLASHING CART...");
}

void plat_net_play_slot(void)
{
    host_play_called = true;
    plat_log("booting active cartridge slot!");
}

void plat_net_ap_start(void) { plat_log("SoftAP RETROCART-SETUP started"); }
void plat_net_ap_stop(void)  { plat_log("SoftAP stopped"); }
void plat_net_use_default_server(void) { plat_log("switched server -> Vercel Cloud default"); }
void plat_net_find_lan(void) { plat_log("searching LAN for local server IP"); }
bool plat_net_is_default_server(const char *url)
{
    return url && strstr(url, ".vercel.app") != NULL;
}

static bool s_mock_save[5] = {true, false, true, false, true};
static int mock_idx(const char *id)
{
    if (!id) return -1;
    if (!strcmp(id, "monvale")) return 0;
    if (!strcmp(id, "minigp")) return 1;
    if (!strcmp(id, "ringroad")) return 2;
    if (!strcmp(id, "lamplight")) return 3;
    if (!strcmp(id, "chomp")) return 4;
    return -1;
}
bool plat_has_save(const char *game_id)
{
    int i = mock_idx(game_id);
    return i >= 0 ? s_mock_save[i] : false;
}
void plat_wipe_save(const char *game_id)
{
    int i = mock_idx(game_id);
    if (i >= 0) s_mock_save[i] = false;
    plat_log("wiped save partition for %s", game_id ? game_id : "?");
}

// Shared Retro Cartridge Library runtime: NVS config, OTA slot switching, rollback confirmation.
#include "cartlib.h"
#include "cart_voice.h"
#include "board.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "cartlib";
#define CARTLIB_NS "cartlib"

static bool s_nvs_ready = false;
static esp_timer_handle_t s_ota_confirm_timer = NULL;

static void ota_confirm_cb(void *arg)
{
    (void)arg;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running || running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY) return;
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_err_t merr = esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "confirmed OTA slot %s valid after healthy boot (%s)",
                 running->label, esp_err_to_name(merr));
    }
}

static esp_err_t ensure_nvs(void)
{
    if (s_nvs_ready) return ESP_OK;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "re-initializing NVS (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err == ESP_OK) s_nvs_ready = true;
    return err;
}

static const esp_partition_t *ota_part_by_slot(uint8_t slot)
{
    if (slot == 0)
        return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    if (slot == 1)
        return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    return NULL;
}

static bool part_is_valid_game(const esp_partition_t *p, esp_app_desc_t *desc)
{
    if (!p) return false;
    if (esp_ota_get_partition_description(p, desc) != ESP_OK) return false;
    if (desc->project_name[0] == '\0') return false;
    /* Ignore if someone accidentally flashed the library itself into an OTA slot */
    if (!strcmp(desc->project_name, "library")) return false;
    return true;
}

esp_err_t cartlib_init(const char *game_id)
{
    esp_err_t err = ensure_nvs();
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_app_desc_t *desc = esp_app_get_description();

    if (running && running->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY) {
        esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
        if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
            /* Defer rollback confirmation by 4s so any crash during screen/audio/game init
             * automatically rolls back to the permanent Library OS (factory) instead of boot-looping! */
            if (!s_ota_confirm_timer) {
                esp_timer_create_args_t ta = {
                    .callback = ota_confirm_cb,
                    .name = "ota_ok",
                };
                if (esp_timer_create(&ta, &s_ota_confirm_timer) == ESP_OK) {
                    esp_timer_start_once(s_ota_confirm_timer, 4000000ULL);
                    ESP_LOGI(TAG, "OTA slot %s pending verify (auto-confirming in 4s)", running->label);
                }
            }
        }
        uint8_t slot = (running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1) ? 1 : 0;
        const char *id = (game_id && game_id[0]) ? game_id : desc->project_name;
        const char *ver = desc->version;
        /* Keep existing SHA if matching id+ver+slot, otherwise update NVS record */
        cartlib_installed_t cur = {0};
        bool keep_sha = cartlib_get_installed(&cur) && cur.slot == slot &&
                        !strcmp(cur.id, id) && !strcmp(cur.version, ver);
        cartlib_set_installed(id, ver, keep_sha ? cur.sha : "", slot);
        /* Automatically bring up the shared in-game Push-to-Talk speaking system! */
        cart_voice_start(id);
    }

    ESP_LOGI(TAG, "booted %s v%s from %s",
             (game_id && game_id[0]) ? game_id : desc->project_name,
             desc->version,
             running ? running->label : "?");
    return err;
}

void cartlib_return_to_library(void)
{
    const esp_partition_t *fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (!fac) {
        ESP_LOGE(TAG, "factory (Library) partition not found!");
        return;
    }
    ESP_LOGI(TAG, "switching boot partition -> factory (Retro Cartridge Library)...");
    esp_err_t err = esp_ota_set_boot_partition(fac);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition(factory) failed: %s", esp_err_to_name(err));
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(80));
    esp_restart();
}

void cartlib_power_off(void)
{
    const esp_partition_t *fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (fac) {
        esp_err_t err = esp_ota_set_boot_partition(fac);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "esp_ota_set_boot_partition(factory) failed: %s", esp_err_to_name(err));
        }
    }
    ESP_LOGI(TAG, "powering off device (next PWR press boots Retro Cartridge Library)");
    vTaskDelay(pdMS_TO_TICKS(60));
    board_power_off();
}

esp_err_t cartlib_set_installed(const char *id, const char *ver, const char *sha, uint8_t slot)
{
    if (ensure_nvs() != ESP_OK) return ESP_FAIL;
    nvs_handle_t h;
    esp_err_t err = nvs_open(CARTLIB_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    if (id)  nvs_set_str(h, "inst_id", id);
    if (ver) nvs_set_str(h, "inst_ver", ver);
    if (sha) nvs_set_str(h, "inst_sha", sha);
    nvs_set_u8(h, "inst_slot", slot);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

const esp_partition_t *cartlib_next_install_partition(uint8_t *slot_out)
{
    cartlib_installed_t cur = {0};
    uint8_t next_slot = 0;
    if (cartlib_get_installed(&cur) && cur.valid && cur.slot == 0) next_slot = 1;
    const esp_partition_t *p = ota_part_by_slot(next_slot);
    if (!p) {
        /* Single-slot max-capacity layout (10 MB ota_0 + permanent factory Library OS) */
        next_slot = 0;
        p = ota_part_by_slot(0);
    }
    if (slot_out) *slot_out = next_slot;
    return p;
}

static uint32_t part_app_image_size(const esp_partition_t *p)
{
    if (!p) return 0;
    uint8_t hdr[24];
    if (esp_partition_read(p, 0, hdr, sizeof(hdr)) != ESP_OK || hdr[0] != 0xE9) return 0;
    uint8_t segs = hdr[1];
    uint8_t hash_appended = hdr[23];
    if (segs == 0 || segs > 16) return 0;

    uint32_t off = 24;
    for (uint8_t i = 0; i < segs; i++) {
        uint8_t sh[8];
        if (off + sizeof(sh) > p->size) return 0;
        if (esp_partition_read(p, off, sh, sizeof(sh)) != ESP_OK) return 0;
        uint32_t dlen = (uint32_t)sh[4] | ((uint32_t)sh[5] << 8)
                      | ((uint32_t)sh[6] << 16) | ((uint32_t)sh[7] << 24);
        if (dlen > p->size || off + 8u + dlen > p->size) return 0;
        off += 8u + dlen;
    }
    off = (off + 16u) & ~15u; /* 0..15 pad bytes + 1 checksum byte */
    if (hash_appended == 1) off += 32u;
    if (off > p->size) off = p->size;
    return off;
}

bool cartlib_storage_info(cartlib_storage_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));

    const esp_partition_t *p0  = ota_part_by_slot(0);
    const esp_partition_t *p1  = ota_part_by_slot(1);
    const esp_partition_t *fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);

    out->ota_slots = (uint8_t)((p0 ? 1 : 0) + (p1 ? 1 : 0));
    if (fac) {
        out->factory_total = fac->size;
        out->factory_used  = part_app_image_size(fac);
    }

    const esp_partition_t *active = p0 ? p0 : p1;
    cartlib_installed_t ci = {0};
    if (cartlib_get_installed(&ci) && ci.valid) {
        const esp_partition_t *ip = ota_part_by_slot(ci.slot);
        if (ip) active = ip;
    }
    if (active) {
        out->slot_total = active->size;
        out->slot_used  = ci.valid ? part_app_image_size(active) : 0;
        out->slot_free  = (out->slot_total > out->slot_used) ? (out->slot_total - out->slot_used) : 0;
        return true;
    }
    return false;
}

bool cartlib_get_installed(cartlib_installed_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->slot = 0xFF;

    uint8_t saved_slot = 0xFF;
    char saved_sha[20] = {0};
    if (ensure_nvs() == ESP_OK) {
        nvs_handle_t h;
        if (nvs_open(CARTLIB_NS, NVS_READONLY, &h) == ESP_OK) {
            uint8_t s = 0xFF;
            if (nvs_get_u8(h, "inst_slot", &s) == ESP_OK) saved_slot = s;
            size_t n = sizeof(saved_sha);
            if (nvs_get_str(h, "inst_sha", saved_sha, &n) != ESP_OK) saved_sha[0] = '\0';
            nvs_close(h);
        }
    }

    /* Try saved slot first, then scan ota_0 and ota_1 so we always reflect true flash contents */
    uint8_t order[3] = {saved_slot, 0, 1};
    for (int i = 0; i < 3; i++) {
        uint8_t sl = order[i];
        if (sl > 1) continue;
        const esp_partition_t *p = ota_part_by_slot(sl);
        esp_app_desc_t desc;
        if (part_is_valid_game(p, &desc)) {
            out->valid = true;
            out->slot = sl;
            snprintf(out->id, sizeof(out->id), "%.23s", desc.project_name);
            snprintf(out->version, sizeof(out->version), "%.31s", desc.version);
            if (sl == saved_slot)
                snprintf(out->sha, sizeof(out->sha), "%.19s", saved_sha);
            return true;
        }
    }
    return false;
}

esp_err_t cartlib_launch_installed(void)
{
    cartlib_installed_t inst;
    if (!cartlib_get_installed(&inst) || !inst.valid) {
        ESP_LOGW(TAG, "no valid game cartridge installed in ota_0/ota_1");
        return ESP_ERR_NOT_FOUND;
    }
    const esp_partition_t *p = ota_part_by_slot(inst.slot);
    if (!p) return ESP_ERR_NOT_FOUND;
    ESP_LOGI(TAG, "launching cartridge %s v%s from %s...", inst.id, inst.version, p->label);
    esp_err_t err = esp_ota_set_boot_partition(p);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(80));
    esp_restart();
    return ESP_OK;
}

bool cartlib_get_net(cartlib_net_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    snprintf(out->server_url, sizeof(out->server_url), "%s", CARTLIB_DEFAULT_SERVER);
    if (ensure_nvs() != ESP_OK) return false;
    nvs_handle_t h;
    if (nvs_open(CARTLIB_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t n = sizeof(out->ssid);
    bool has_ssid = (nvs_get_str(h, "wifi_ssid", out->ssid, &n) == ESP_OK && out->ssid[0] != '\0');
    n = sizeof(out->pass);
    if (nvs_get_str(h, "wifi_pass", out->pass, &n) != ESP_OK) out->pass[0] = '\0';
    n = sizeof(out->server_url);
    if (nvs_get_str(h, "server_url", out->server_url, &n) != ESP_OK || out->server_url[0] == '\0') {
        snprintf(out->server_url, sizeof(out->server_url), "%s", CARTLIB_DEFAULT_SERVER);
    }
    nvs_close(h);
    return has_ssid;
}

esp_err_t cartlib_set_net(const cartlib_net_t *in)
{
    if (!in || ensure_nvs() != ESP_OK) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err = nvs_open(CARTLIB_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "wifi_ssid", in->ssid);
    nvs_set_str(h, "wifi_pass", in->pass);
    if (in->server_url[0]) nvs_set_str(h, "server_url", in->server_url);
    err = nvs_commit(h);
    nvs_close(h);
    if (err == ESP_OK && in->ssid[0]) {
        cartlib_wifi_remember(in->ssid, in->pass);
    }
    return err;
}

#define CARTLIB_MAX_KNOWN_WIFI 6

esp_err_t cartlib_wifi_remember(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0] || ensure_nvs() != ESP_OK) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err = nvs_open(CARTLIB_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    char ssids[CARTLIB_MAX_KNOWN_WIFI][33] = {{0}};
    char passes[CARTLIB_MAX_KNOWN_WIFI][65] = {{0}};
    int count = 0;

    for (int i = 0; i < CARTLIB_MAX_KNOWN_WIFI; i++) {
        char ks[8], kp[8];
        snprintf(ks, sizeof(ks), "w_s%d", i);
        snprintf(kp, sizeof(kp), "w_p%d", i);
        size_t sn = sizeof(ssids[0]), pn = sizeof(passes[0]);
        if (nvs_get_str(h, ks, ssids[count], &sn) == ESP_OK && ssids[count][0]) {
            if (nvs_get_str(h, kp, passes[count], &pn) != ESP_OK) passes[count][0] = '\0';
            if (strcmp(ssids[count], ssid) != 0) count++;
            else ssids[count][0] = '\0';
        }
    }

    /* Put newest/active network at slot 0 (MRU order) */
    nvs_set_str(h, "w_s0", ssid);
    nvs_set_str(h, "w_p0", pass ? pass : "");
    for (int i = 0; i < count && (i + 1) < CARTLIB_MAX_KNOWN_WIFI; i++) {
        char ks[8], kp[8];
        snprintf(ks, sizeof(ks), "w_s%d", i + 1);
        snprintf(kp, sizeof(kp), "w_p%d", i + 1);
        nvs_set_str(h, ks, ssids[i]);
        nvs_set_str(h, kp, passes[i]);
    }
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

bool cartlib_wifi_lookup(const char *ssid, char *pass_out, size_t pass_n)
{
    if (!ssid || !ssid[0] || ensure_nvs() != ESP_OK) return false;
    nvs_handle_t h;
    if (nvs_open(CARTLIB_NS, NVS_READONLY, &h) != ESP_OK) return false;

    /* Check current active wifi_ssid first */
    char cur[33] = {0};
    size_t cn = sizeof(cur);
    if (nvs_get_str(h, "wifi_ssid", cur, &cn) == ESP_OK && !strcmp(cur, ssid)) {
        if (pass_out && pass_n) {
            size_t pn = pass_n;
            if (nvs_get_str(h, "wifi_pass", pass_out, &pn) != ESP_OK) pass_out[0] = '\0';
        }
        nvs_close(h);
        return true;
    }

    for (int i = 0; i < CARTLIB_MAX_KNOWN_WIFI; i++) {
        char ks[8], kp[8], sbuf[33] = {0};
        snprintf(ks, sizeof(ks), "w_s%d", i);
        snprintf(kp, sizeof(kp), "w_p%d", i);
        size_t sn = sizeof(sbuf);
        if (nvs_get_str(h, ks, sbuf, &sn) == ESP_OK && !strcmp(sbuf, ssid)) {
            if (pass_out && pass_n) {
                size_t pn = pass_n;
                if (nvs_get_str(h, kp, pass_out, &pn) != ESP_OK) pass_out[0] = '\0';
            }
            nvs_close(h);
            return true;
        }
    }
    nvs_close(h);
    return false;
}

const char *cartlib_running_version(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();
    return (desc && desc->version[0]) ? desc->version : "0.0.0";
}

void cartlib_device_id(char out[18])
{
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void parse_semver(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s) return;
    while (*s == 'v' || *s == 'V' || *s == ' ') s++;
    int idx = 0;
    while (*s && idx < 3) {
        if (*s >= '0' && *s <= '9') {
            v[idx] = v[idx] * 10 + (*s - '0');
        } else if (*s == '.') {
            idx++;
        } else {
            break;
        }
        s++;
    }
}

int cartlib_cmp_ver(const char *a, const char *b)
{
    int va[3], vb[3];
    parse_semver(a, va);
    parse_semver(b, vb);
    for (int i = 0; i < 3; i++) {
        if (va[i] < vb[i]) return -1;
        if (va[i] > vb[i]) return 1;
    }
    return 0;
}

bool cartlib_combo_tick(bool boot_down, bool pwr_down, int64_t now_us)
{
    cart_voice_button_tick(boot_down, pwr_down, now_us);

    static bool s_holding = false;
    static bool s_fired = false;
    static int64_t s_t0 = 0;
    if (boot_down && pwr_down) {
        if (!s_holding) {
            s_holding = true;
            s_fired = false;
            s_t0 = now_us;
        } else if (!s_fired && (now_us - s_t0) >= CARTLIB_COMBO_HOLD_US) {
            s_fired = true;
            return true;
        }
    } else {
        s_holding = false;
        s_fired = false;
    }
    return false;
}

/* Dedicated persistent save partition lookup table (matches each game's store.c magic). */
typedef struct {
    const char *game_id;
    const char *part_name;
    uint32_t    magic;
} save_map_t;

static const save_map_t SAVE_MAP[] = {
    {"monvale",   "mon",  0x314E4F4Du}, /* MON1 */
    {"minigp",    "kart", 0x3154524Bu}, /* KRT1 */
    {"lamplight", "lamp", 0x31504D4Cu}, /* LMP1 */
    {"ringroad",  "city", 0x31595443u}, /* CTY1 */
    {"chomp",     "pet",  0x31544550u}, /* PET1 */
    {"gigawatt",  "giga",  0x31474947u}, /* GIG1 */
    {"cryptrush", "crypt", 0x31505243u}, /* CRP1 */
    {"warpdrift",  "warp",  0x31505257u}, /* WRP1 */
    {"nightheist", "heist",  0x31545348u}, /* HST1 */
    {"isekai",     "isekai", 0x314B5349u}, /* ISK1 */
    {"novawing",   "nova",   0x31564F4Eu}, /* NOV1 */
    {"botanica",   "flora",  0x31524C46u}, /* FLR1 */
};

static const save_map_t *find_save_map(const char *game_id)
{
    if (!game_id) return NULL;
    for (size_t i = 0; i < sizeof(SAVE_MAP) / sizeof(SAVE_MAP[0]); i++) {
        if (!strcmp(SAVE_MAP[i].game_id, game_id)) return &SAVE_MAP[i];
    }
    return NULL;
}

bool cartlib_has_save(const char *game_id)
{
    if (!game_id || !game_id[0]) return false;
    const save_map_t *m = find_save_map(game_id);
    if (m) {
        const esp_partition_t *p = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, m->part_name);
        if (p) {
            /* Each store.c writes 512-byte slots starting with a 4-byte magic word. */
            for (size_t off = 0; off < p->size; off += 512) {
                uint32_t magic = 0;
                if (esp_partition_read(p, off, &magic, sizeof(magic)) == ESP_OK && magic == m->magic) {
                    return true;
                }
            }
            return false;
        }
        /* NVS fallback for mapped games installed via Wi-Fi OTA */
        if (ensure_nvs() == ESP_OK) {
            nvs_handle_t h;
            if (nvs_open(m->part_name, NVS_READONLY, &h) == ESP_OK) {
                size_t sz = 0;
                bool ok = (nvs_get_blob(h, "save", NULL, &sz) == ESP_OK && sz > 0);
                nvs_close(h);
                return ok;
            }
        }
        return false;
    }

    /* Dynamic zero-reflash discovery for ANY future OTA game:
     * 1) Dedicated data partition whose label matches game_id (first 15 chars)
     * 2) NVS namespace matching game_id (first 15 chars) with a "save" blob */
    char ns[16];
    snprintf(ns, sizeof(ns), "%.15s", game_id);
    const esp_partition_t *dp = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, ns);
    if (dp && dp->subtype != ESP_PARTITION_SUBTYPE_DATA_NVS &&
        dp->subtype != ESP_PARTITION_SUBTYPE_DATA_OTA) {
        uint32_t w = 0xFFFFFFFFu;
        if (esp_partition_read(dp, 0, &w, sizeof(w)) == ESP_OK && w != 0xFFFFFFFFu && w != 0u) {
            return true;
        }
    }
    if (ensure_nvs() == ESP_OK) {
        nvs_handle_t h;
        if (nvs_open(ns, NVS_READONLY, &h) == ESP_OK) {
            size_t sz = 0;
            bool ok = (nvs_get_blob(h, "save", NULL, &sz) == ESP_OK && sz > 0);
            nvs_close(h);
            return ok;
        }
    }
    return false;
}

esp_err_t cartlib_wipe_save(const char *game_id)
{
    if (!game_id || !game_id[0]) return ESP_ERR_INVALID_ARG;
    const save_map_t *m = find_save_map(game_id);
    if (m) {
        const esp_partition_t *p = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, m->part_name);
        if (p) {
            ESP_LOGI(TAG, "erasing save partition '%s' for %s (%lu KB)",
                     p->label, game_id, (unsigned long)(p->size / 1024));
            return esp_partition_erase_range(p, 0, p->size);
        }
        if (ensure_nvs() == ESP_OK) {
            nvs_handle_t h;
            if (nvs_open(m->part_name, NVS_READWRITE, &h) == ESP_OK) {
                nvs_erase_all(h);
                esp_err_t err = nvs_commit(h);
                nvs_close(h);
                return err;
            }
        }
        return ESP_ERR_NOT_FOUND;
    }

    char ns[16];
    snprintf(ns, sizeof(ns), "%.15s", game_id);
    const esp_partition_t *dp = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, ns);
    if (dp && dp->subtype != ESP_PARTITION_SUBTYPE_DATA_NVS &&
        dp->subtype != ESP_PARTITION_SUBTYPE_DATA_OTA) {
        ESP_LOGI(TAG, "erasing dynamic save partition '%s' for %s", dp->label, game_id);
        return esp_partition_erase_range(dp, 0, dp->size);
    }
    if (ensure_nvs() == ESP_OK) {
        nvs_handle_t h;
        if (nvs_open(ns, NVS_READWRITE, &h) == ESP_OK) {
            nvs_erase_all(h);
            esp_err_t err = nvs_commit(h);
            nvs_close(h);
            return err;
        }
    }
    return ESP_ERR_NOT_FOUND;
}

uint16_t cartlib_node_id(void)
{
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    return cart_node_id_from_mac(mac);
}

bool cartlib_get_avatar(cart_avatar_t *out)
{
    if (!out) return false;
    cart_avatar_default(out);
    if (ensure_nvs() != ESP_OK) return false;
    nvs_handle_t h;
    if (nvs_open(CARTLIB_NS, NVS_READONLY, &h) != ESP_OK) return false;
    cart_avatar_t tmp = {0};
    size_t sz = sizeof(tmp);
    bool ok = (nvs_get_blob(h, "avatar_v1", &tmp, &sz) == ESP_OK &&
               sz == sizeof(tmp) && tmp.magic == CART_AVATAR_MAGIC);
    nvs_close(h);
    if (ok) {
        cart_avatar_sanitize(&tmp);
        *out = tmp;
        return true;
    }
    return false;
}

esp_err_t cartlib_set_avatar(const cart_avatar_t *in)
{
    if (!in || ensure_nvs() != ESP_OK) return ESP_ERR_INVALID_ARG;
    cart_avatar_t clean = *in;
    clean.registered = 1;
    cart_avatar_sanitize(&clean);
    nvs_handle_t h;
    esp_err_t err = nvs_open(CARTLIB_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "avatar_v1", &clean, sizeof(clean));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved registered avatar '%s' (dna=0x%08lX)",
                 clean.name, (unsigned long)cart_avatar_pack(&clean));
    }
    return err;
}

bool cartlib_has_registered_avatar(void)
{
    cart_avatar_t av;
    return cartlib_get_avatar(&av) && av.registered != 0;
}

#define CART_PARTY_MAGIC 0x31545250u /* "PRT1" */

bool cartlib_get_party_handoff(cart_party_handoff_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (ensure_nvs() != ESP_OK) return false;
    nvs_handle_t h;
    if (nvs_open(CARTLIB_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t sz = sizeof(*out);
    bool ok = (nvs_get_blob(h, "party_v1", out, &sz) == ESP_OK &&
               sz == sizeof(*out) && out->magic == CART_PARTY_MAGIC && out->active);
    nvs_close(h);
    if (!ok) memset(out, 0, sizeof(*out));
    return ok;
}

esp_err_t cartlib_set_party_handoff(const cart_party_handoff_t *in)
{
    if (!in || ensure_nvs() != ESP_OK) return ESP_ERR_INVALID_ARG;
    cart_party_handoff_t clean = *in;
    clean.magic = CART_PARTY_MAGIC;
    if (clean.count > PARK_MAX_PLAYERS) clean.count = PARK_MAX_PLAYERS;
    nvs_handle_t h;
    esp_err_t err = nvs_open(CARTLIB_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "party_v1", &clean, sizeof(clean));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

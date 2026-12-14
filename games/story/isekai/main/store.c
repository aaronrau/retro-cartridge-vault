// Isekai Hero hybrid flash save: dedicated 64 KB "isekai" partition (0xF70000, magic "ISK1"),
// with seamless automatic NVS fallback ("isekai" / "save") for OTA onto older partition tables.
#include "store.h"

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store";

#define SLOT   512
#define SECTOR 4096
#define MAGIC  0x314B5349u   /* "ISK1" */

typedef struct {
    uint32_t magic, seq;
    uint16_t len, pad;
    uint32_t crc;
} hdr_t;

static const esp_partition_t *s_part;
static int s_slots, s_newest = -1;
static uint32_t s_seq;
static bool s_nvs_ok;

static bool slot_ok(int i, hdr_t *h, uint8_t *data, size_t max)
{
    if (esp_partition_read(s_part, (size_t)i * SLOT, h, sizeof(*h)) != ESP_OK) return false;
    if (h->magic != MAGIC || h->len == 0 || h->len > SLOT - sizeof(*h)) return false;
    uint8_t buf[SLOT];
    if (esp_partition_read(s_part, (size_t)i * SLOT + sizeof(*h), buf, h->len) != ESP_OK) return false;
    if (esp_rom_crc32_le(0, buf, h->len) != h->crc) return false;
    if (data) memcpy(data, buf, h->len < max ? h->len : max);
    return true;
}

esp_err_t store_init(void)
{
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "isekai");
    if (s_part) {
        s_slots = (int)(s_part->size / SLOT);
        int valid = 0;
        for (int i = 0; i < s_slots; i++) {
            hdr_t h;
            if (!slot_ok(i, &h, NULL, 0)) continue;
            valid++;
            if (s_newest < 0 || (int32_t)(h.seq - s_seq) > 0) { s_newest = i; s_seq = h.seq; }
        }
        ESP_LOGI(TAG, "isekai partition %lu KB at 0x%lx: %d saves",
                 (unsigned long)s_part->size / 1024, (unsigned long)s_part->address, valid);
        return ESP_OK;
    }

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    s_nvs_ok = (err == ESP_OK);
    ESP_LOGI(TAG, "isekai partition absent; using NVS fallback (%s)", s_nvs_ok ? "ok" : "unavailable");
    return err;
}

bool store_save(const void *rec, size_t n)
{
    if (n == 0 || n > SLOT - sizeof(*((hdr_t *)0))) return false;
    if (s_part) {
        int i = (s_newest + 1) % s_slots;
        size_t off = (size_t)i * SLOT;
        if (off % SECTOR == 0 && esp_partition_erase_range(s_part, off, SECTOR) != ESP_OK) return false;
        uint8_t buf[SLOT];
        hdr_t h = {.magic = MAGIC, .seq = s_seq + 1, .len = (uint16_t)n, .crc = esp_rom_crc32_le(0, rec, n)};
        memcpy(buf, &h, sizeof(h));
        memcpy(buf + sizeof(h), rec, n);
        if (esp_partition_write(s_part, off, buf, sizeof(h) + n) != ESP_OK) return false;
        s_newest = i;
        s_seq++;
        return true;
    }
    if (!s_nvs_ok) return false;
    nvs_handle_t h;
    if (nvs_open("isekai", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, "save", rec, n);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

size_t store_load(void *rec, size_t n)
{
    if (s_part) {
        hdr_t h;
        if (s_newest < 0 || !slot_ok(s_newest, &h, rec, n)) return 0;
        return h.len < n ? h.len : n;
    }
    if (!s_nvs_ok) return 0;
    nvs_handle_t h;
    if (nvs_open("isekai", NVS_READONLY, &h) != ESP_OK) return 0;
    size_t len = n;
    esp_err_t err = nvs_get_blob(h, "save", rec, &len);
    nvs_close(h);
    return err == ESP_OK ? len : 0;
}

esp_err_t store_wipe(void)
{
    if (s_part) {
        s_newest = -1;
        s_seq = 0;
        return esp_partition_erase_range(s_part, 0, s_part->size);
    }
    if (!s_nvs_ok) return ESP_ERR_NOT_FOUND;
    nvs_handle_t h;
    if (nvs_open("isekai", NVS_READWRITE, &h) != ESP_OK) return ESP_FAIL;
    nvs_erase_all(h);
    nvs_commit(h);
    nvs_close(h);
    return ESP_OK;
}

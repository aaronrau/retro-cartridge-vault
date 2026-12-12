// The city save, in the 64 KB "city" flash partition, as a log: 128 slots of 512 bytes, each
// written once and then left alone. A save goes into the slot after the newest one; entering a
// new 4 KB sector erases it first. Loading takes the valid slot with the highest sequence number,
// so a save cut off by power loss leaves the one before it in place. Wear: one sector erase per
// eight saves, spread over sixteen sectors.
#include "store.h"

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"

static const char *TAG = "store";

#define SLOT       512
#define SECTOR     4096
#define MAGIC      0x31595443u   /* "CTY1" */

typedef struct {
    uint32_t magic, seq;
    uint16_t len, pad;
    uint32_t crc;
} hdr_t;

static const esp_partition_t *s_part;
static int s_slots, s_newest = -1;
static uint32_t s_seq;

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
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "city");
    if (!s_part) {
        ESP_LOGE(TAG, "no 'city' partition: progress will not be saved");
        return ESP_ERR_NOT_FOUND;
    }
    s_slots = s_part->size / SLOT;
    int valid = 0;
    for (int i = 0; i < s_slots; i++) {
        hdr_t h;
        if (!slot_ok(i, &h, NULL, 0)) continue;
        valid++;
        if (s_newest < 0 || (int32_t)(h.seq - s_seq) > 0) { s_newest = i; s_seq = h.seq; }
    }
    ESP_LOGI(TAG, "city partition %lu KB at 0x%lx: %d saves, newest slot %d (#%lu)", (unsigned long)s_part->size / 1024,
             (unsigned long)s_part->address, valid, s_newest, (unsigned long)s_seq);
    return ESP_OK;
}

bool store_save(const void *rec, size_t n)
{
    if (!s_part || n == 0 || n > SLOT - sizeof(hdr_t)) return false;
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

size_t store_load(void *rec, size_t n)
{
    hdr_t h;
    if (!s_part || s_newest < 0 || !slot_ok(s_newest, &h, rec, n)) return 0;
    return h.len < n ? h.len : n;
}

esp_err_t store_wipe(void)
{
    if (!s_part) return ESP_ERR_NOT_FOUND;
    s_newest = -1;
    s_seq = 0;
    return esp_partition_erase_range(s_part, 0, s_part->size);
}

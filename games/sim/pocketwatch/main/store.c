// POCKET WATCH NVS persistent preferences, timezone, tide port offset & RTC epoch continuity.
#include "store.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store";
static bool s_nvs_ok;

esp_err_t store_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    s_nvs_ok = (err == ESP_OK);
    ESP_LOGI(TAG, "NVS pocketwatch store (%s)", s_nvs_ok ? "ok" : "unavailable");
    return err;
}

bool store_save(const void *rec, size_t n)
{
    if (!s_nvs_ok || !rec || n == 0) return false;
    nvs_handle_t h;
    if (nvs_open("pwatch", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, "save", rec, n);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

size_t store_load(void *rec, size_t n)
{
    if (!s_nvs_ok || !rec || n == 0) return 0;
    nvs_handle_t h;
    if (nvs_open("pwatch", NVS_READONLY, &h) != ESP_OK) return 0;
    size_t len = n;
    esp_err_t err = nvs_get_blob(h, "save", rec, &len);
    nvs_close(h);
    return err == ESP_OK ? len : 0;
}

esp_err_t store_wipe(void)
{
    if (!s_nvs_ok) return ESP_ERR_NOT_FOUND;
    nvs_handle_t h;
    if (nvs_open("pwatch", NVS_READWRITE, &h) != ESP_OK) return ESP_FAIL;
    nvs_erase_all(h);
    nvs_commit(h);
    nvs_close(h);
    return ESP_OK;
}

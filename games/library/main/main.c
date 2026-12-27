// Retro Cartridge Game Library OS — permanent factory launcher, Wi-Fi OTA store & brick-proof Stage-2 OS updater.
#include "audio.h"
#include "board.h"
#include "cartlib.h"
#include "console.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_image_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "input.h"
#include "lib.h"
#include "mbedtls/sha256.h"
#include "net_esp.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "park_net_esp.h"
#include "screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *TAG = "library";

static bool sha256_partition(const esp_partition_t *part, uint32_t len, uint8_t *buf4k, char out_hex[65])
{
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    for (uint32_t off = 0; off < len; off += 4096u) {
        uint32_t chunk = (len - off > 4096u) ? 4096u : (len - off);
        if (esp_partition_read(part, off, buf4k, chunk) != ESP_OK) {
            mbedtls_sha256_free(&sha);
            return false;
        }
        mbedtls_sha256_update(&sha, buf4k, chunk);
    }
    uint8_t digest[32];
    mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);
    for (int i = 0; i < 32; i++) snprintf(out_hex + i * 2, 3, "%02x", digest[i]);
    return true;
}

static void clear_os_update_nvs(void)
{
    nvs_handle_t h;
    if (nvs_open("cartlib", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, "os_upd_size");
        nvs_erase_key(h, "os_upd_sha");
        nvs_commit(h);
        nvs_close(h);
    }
}

/* Brick-proof Stage-2 OS Self-Updater:
 * Whenever Library OS boots from ota_0/ota_1 (staged over Wi-Fi), it:
 *   1) Verifies its own OTA partition image via esp_image_verify() + SHA-256.
 *   2) Calls esp_ota_mark_app_valid_cancel_rollback() BEFORE touching factory
 *      so any power loss mid-write simply re-boots this verified OTA slot and retries!
 *   3) Copies 4 KB sectors into factory, verifies factory readback SHA-256 + esp_image_verify().
 *   4) Switches boot partition back to factory and reboots into the updated Arcade OS! */
static void maybe_run_stage2_os_self_update(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running || running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY) return;

    const esp_app_desc_t *desc = esp_app_get_description();
    ESP_LOGI(TAG, "STAGE 2 OS SELF-UPDATE: running v%s from %s -> installing into factory",
             desc ? desc->version : "?", running->label);

    esp_err_t nerr = nvs_flash_init();
    if (nerr == ESP_ERR_NVS_NO_FREE_PAGES || nerr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nerr = nvs_flash_init();
    }

    ESP_ERROR_CHECK(board_init());
    lib_init();
    lib_enter_os_flash_ui(desc ? desc->version : "");
    if (screen_start() == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(180));
    }

    const esp_partition_t *fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (!fac) {
        ESP_LOGE(TAG, "Stage 2 aborted: factory partition missing!");
        lib_on_install_progress(INST_ERROR, 0, 0, "NO FACTORY PART");
        vTaskDelay(pdMS_TO_TICKS(2500));
        esp_restart();
    }

    lib_on_install_progress(INST_VERIFY, 0, 100, "CHECKING IMAGE...");

    esp_partition_pos_t src_pos = {.offset = running->address, .size = running->size};
    esp_image_metadata_t src_meta = {0};
    esp_err_t verr = esp_image_verify(ESP_IMAGE_VERIFY, &src_pos, &src_meta);
    uint32_t img_len = src_meta.image_len;
    if (verr != ESP_OK || img_len < 32768u || img_len > fac->size || img_len > running->size) {
        ESP_LOGE(TAG, "Stage 2 source verify failed: err=%s len=%lu (fac=%lu)",
                 esp_err_to_name(verr), (unsigned long)img_len, (unsigned long)fac->size);
        lib_on_install_progress(INST_ERROR, 0, 0, "BAD STAGE IMAGE");
        clear_os_update_nvs();
        esp_ota_set_boot_partition(fac);
        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_restart();
    }

    uint8_t *buf = heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(4096);
    if (!buf) {
        ESP_LOGE(TAG, "Stage 2 OOM allocating 4 KB copy buffer");
        esp_ota_set_boot_partition(fac);
        esp_restart();
    }

    char src_hex[65] = {0};
    if (!sha256_partition(running, img_len, buf, src_hex)) {
        ESP_LOGE(TAG, "Stage 2 failed to hash running partition");
        free(buf);
        esp_ota_set_boot_partition(fac);
        esp_restart();
    }

    /* Cross-check against Stage-1 expected SHA-256 stored in NVS (if present) */
    char nvs_sha[65] = {0};
    if (nerr == ESP_OK) {
        nvs_handle_t h;
        if (nvs_open("cartlib", NVS_READONLY, &h) == ESP_OK) {
            size_t sn = sizeof(nvs_sha);
            if (nvs_get_str(h, "os_upd_sha", nvs_sha, &sn) != ESP_OK) nvs_sha[0] = '\0';
            nvs_close(h);
        }
    }
    if (strlen(nvs_sha) == 64 && strcasecmp(src_hex, nvs_sha) != 0) {
        ESP_LOGE(TAG, "Stage 2 SHA mismatch vs NVS! got=%s exp=%s", src_hex, nvs_sha);
        lib_on_install_progress(INST_ERROR, 0, img_len, "SHA MISMATCH");
        clear_os_update_nvs();
        free(buf);
        esp_ota_set_boot_partition(fac);
        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_restart();
    }

    /* CRITICAL BRICK-PROOF COMMIT:
     * Mark this verified OTA copy VALID before erasing a single sector of factory!
     * If power drops mid-write, the bootloader boots this valid OTA copy again and finishes cleanly. */
    esp_err_t merr = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "Stage 2 source verified (%lu B, sha=%.16s...); marked %s valid (%s)",
             (unsigned long)img_len, src_hex, running->label, esp_err_to_name(merr));

    bool verified = false;
    for (int attempt = 0; attempt < 3 && !verified; attempt++) {
        ESP_LOGI(TAG, "Stage 2 writing factory @ 0x%lx (%lu B, attempt %d/3)...",
                 (unsigned long)fac->address, (unsigned long)img_len, attempt + 1);
        lib_on_install_progress(INST_DOWNLOAD, 0, img_len, "UPDATING FACTORY");

        bool copy_ok = true;
        for (uint32_t off = 0; off < img_len; off += 4096u) {
            uint32_t chunk = (img_len - off > 4096u) ? 4096u : (img_len - off);
            if (esp_partition_read(running, off, buf, chunk) != ESP_OK ||
                esp_partition_erase_range(fac, off, 4096u) != ESP_OK ||
                esp_partition_write(fac, off, buf, chunk) != ESP_OK) {
                ESP_LOGE(TAG, "Stage 2 flash error at offset 0x%lx", (unsigned long)off);
                copy_ok = false;
                break;
            }
            if ((off & 0x7FFFu) == 0 || (off + chunk) >= img_len) {
                lib_on_install_progress(INST_DOWNLOAD, off + chunk, img_len, "UPDATING FACTORY");
                vTaskDelay(pdMS_TO_TICKS(15));
            }
        }
        if (!copy_ok) continue;

        lib_on_install_progress(INST_VERIFY, img_len, img_len, "VERIFYING OS...");
        vTaskDelay(pdMS_TO_TICKS(20));

        char dst_hex[65] = {0};
        if (!sha256_partition(fac, img_len, buf, dst_hex)) continue;
        if (strcasecmp(src_hex, dst_hex) != 0) {
            ESP_LOGE(TAG, "Stage 2 factory readback SHA mismatch! dst=%.16s src=%.16s", dst_hex, src_hex);
            continue;
        }

        esp_partition_pos_t fac_pos = {.offset = fac->address, .size = fac->size};
        esp_image_metadata_t fac_meta = {0};
        if (esp_image_verify(ESP_IMAGE_VERIFY, &fac_pos, &fac_meta) != ESP_OK ||
            fac_meta.image_len != img_len) {
            ESP_LOGE(TAG, "Stage 2 esp_image_verify(factory) failed!");
            continue;
        }
        verified = true;
    }

    free(buf);

    if (!verified) {
        /* Leave otadata pointing at valid running OTA copy so reboot retries safely! */
        ESP_LOGE(TAG, "Stage 2 failed 3 attempts; rebooting into %s to retry!", running->label);
        lib_on_install_progress(INST_ERROR, 0, img_len, "RETRYING UPDATE");
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }

    clear_os_update_nvs();
    ESP_ERROR_CHECK(esp_ota_set_boot_partition(fac));
    ESP_LOGI(TAG, "STAGE 2 COMPLETE! factory verified (v%s, sha=%.16s...) -> rebooting into factory!",
             desc ? desc->version : "?", src_hex);
    lib_on_install_progress(INST_DONE, img_len, img_len, "ARCADE OS READY!");
    vTaskDelay(pdMS_TO_TICKS(900));
    esp_restart();
}

void app_main(void)
{
    /* If booted from an OTA slot during Wi-Fi Arcade OS self-update, commit into factory & reboot! */
    maybe_run_stage2_os_self_update();

    ESP_LOGI(TAG, "Retro Cartridge Library v%s starting (PSRAM %u KB, internal %u KB)",
             cartlib_running_version(),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    ESP_ERROR_CHECK(board_init());
    cartlib_init("library");
    if (board_audio_init() != ESP_OK) ESP_LOGW(TAG, "audio codec unavailable");
    ESP_ERROR_CHECK(audio_init());
    lib_init();
    ESP_ERROR_CHECK(net_esp_start());
    ESP_ERROR_CHECK(park_net_esp_start());
    ESP_ERROR_CHECK(screen_start());
    if (input_start() != ESP_OK) ESP_LOGW(TAG, "touch/buttons unavailable");
    console_start();

    ESP_LOGI(TAG, "Library ready: internal %u KB free (min %u KB)",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024,
             heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024);
}

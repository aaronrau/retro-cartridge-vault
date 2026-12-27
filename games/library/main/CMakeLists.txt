idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "console.c" "plat_esp.c" "net_esp.c"
         "park_net_esp.c" "park_link.c" "park_world.c" "park_draw.c" "lib.c" "draw.c" "gfx.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition app_update bootloader_support nvs_flash esp_wifi esp_netif esp_event bt
                  esp_http_client esp_http_server lwip json mbedtls vfs board pix8 cartlib)
set_source_files_properties(screen.c draw.c park_draw.c gfx.c park_world.c audio.c PROPERTIES COMPILE_OPTIONS "-O3")

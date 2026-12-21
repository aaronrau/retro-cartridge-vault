idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "console.c" "store.c" "wifi_sync.c" "plat_esp.c"
         "clock_astro.c" "render3d.c" "draw.c" "game.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition nvs_flash vfs esp_wifi esp_netif esp_event lwip board cartlib)
set_source_files_properties(screen.c render3d.c draw.c game.c clock_astro.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")

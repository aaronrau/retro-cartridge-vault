idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "console.c" "store.c" "plat_esp.c"
         "render3d.c" "scenes.c" "draw.c" "game.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition nvs_flash vfs board cartlib)
set_source_files_properties(screen.c render3d.c scenes.c draw.c game.c audio.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")

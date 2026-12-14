idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "console.c" "store.c" "plat_esp.c"
         "engine3d.c" "meshes.c" "game.c" "draw.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition nvs_flash vfs sam board pix8 cartlib)
set_source_files_properties(screen.c engine3d.c meshes.c draw.c game.c audio.c PROPERTIES COMPILE_OPTIONS "-O3")

idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "mic_esp.c" "console.c" "store.c" "plat_esp.c"
         "emo_dsp.c" "game.c" "draw.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition nvs_flash vfs board pix8 cartlib)
set_source_files_properties(screen.c draw.c game.c emo_dsp.c mic_esp.c PROPERTIES COMPILE_OPTIONS "-O3")

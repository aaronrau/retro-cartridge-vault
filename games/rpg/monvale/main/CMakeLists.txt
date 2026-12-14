idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "console.c" "store.c" "plat_esp.c" "ble_mp.c"
         "game.c" "mons.c" "world.c" "battle.c" "mp.c" "help.c" "draw.c" "gfx.c" "mv_art_data.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition vfs bt sam board pix8 cartlib)
set_source_files_properties(screen.c draw.c gfx.c mv_art_data.c audio.c mons.c PROPERTIES COMPILE_OPTIONS "-O3")

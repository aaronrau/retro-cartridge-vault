idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "console.c" "store.c" "plat_esp.c" "ble_mp.c"
         "game.c" "mp.c" "battle.c" "world.c" "data.c" "art.c" "draw.c" "music.c" "help.c" "gfx.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_usb_serial_jtag esp_lcd esp_timer esp_psram
                  esp_rom esp_partition vfs bt sam board pix8 cartlib)
# The per-frame paths: drawing, the band renderer, the mixer and its synthesiser.
set_source_files_properties(screen.c draw.c gfx.c battle.c audio.c music.c PROPERTIES COMPILE_OPTIONS "-O3")

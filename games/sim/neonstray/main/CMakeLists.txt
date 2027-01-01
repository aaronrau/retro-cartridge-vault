idf_component_register(
    SRCS "main.c" "screen.c" "input.c" "audio.c" "voice.c" "store.c" "console.c" "plat_esp.c"
         "gfx.c" "world.c" "cat_rig.c" "cat_ai.c" "iso_draw.c" "game.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_usb_serial_jtag
                  esp_lcd esp_timer esp_psram esp_rom esp_partition nvs_flash vfs
                  board pix8 cartlib
)
set_source_files_properties(screen.c gfx.c cat_rig.c iso_draw.c audio.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")

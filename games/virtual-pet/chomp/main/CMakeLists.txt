idf_component_register(
    SRCS "main.c" "ui.c" "pie_nn.S" "voice.c" "audio.c" "dialog.c" "console.c" "s2i.c" "motion.c"
         "game.c" "games.c" "extras.c" "draw.c" "gfx.c" "lines.c" "help.c" "sense.c" "store.c" "plat_esp.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_spi
                  esp_lcd esp_timer esp_psram esp_rom sam board pix8 cartlib
                  esp_driver_usb_serial_jtag vfs esp_partition)


# dialog.chomp (text) -> dialog.bin (packed binary read in place from flash). Standard-library
# Python only; phonemes come from phonemes.tsv (refresh with --update-phonemes, see README).
idf_build_get_property(python PYTHON)
set(DLG_TOOL "${CMAKE_CURRENT_LIST_DIR}/../../../../tools/compile_dialog.py")
set(DLG_BIN "${CMAKE_CURRENT_BINARY_DIR}/dialog.bin")
add_custom_command(
    OUTPUT "${DLG_BIN}"
    COMMAND "${python}" "${DLG_TOOL}" "${CMAKE_CURRENT_LIST_DIR}/dialog.chomp"
            "${CMAKE_CURRENT_LIST_DIR}/phonemes.tsv" "${DLG_BIN}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/dialog.chomp" "${CMAKE_CURRENT_LIST_DIR}/phonemes.tsv" "${DLG_TOOL}"
    COMMENT "Compiling dialog.chomp -> dialog.bin"
    VERBATIM)
add_custom_target(dialog_bin DEPENDS "${DLG_BIN}")
add_dependencies(${COMPONENT_LIB} dialog_bin)
target_add_binary_data(${COMPONENT_LIB} "${DLG_BIN}" BINARY)

# Speech-to-intent model, trained and exported by tools/s2i/train.py.
target_add_binary_data(${COMPONENT_LIB} "s2i.bin" BINARY)
# Everything is built for size (-Os) except the per-frame hot paths. s2i.c's float
# requantisation must also round exactly like the PC reference: no fused multiply-add.
set_source_files_properties(ui.c audio.c gfx.c PROPERTIES COMPILE_OPTIONS "-O3")
set_source_files_properties(s2i.c PROPERTIES COMPILE_OPTIONS "-O3;-ffp-contract=off")

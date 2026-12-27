idf_component_register(
    SRCS "cartlib.c" "cart_avatar.c" "cart_parkcode.c" "cart_voice_codec.c" "cart_voice.c"
    INCLUDE_DIRS "include"
    REQUIRES app_update nvs_flash esp_timer esp_hw_support spi_flash board
    PRIV_REQUIRES bt esp_psram
)

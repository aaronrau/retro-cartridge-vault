idf_component_register(
    SRCS "cartlib.c" "cart_avatar.c" "cart_parkcode.c"
    INCLUDE_DIRS "include"
    REQUIRES app_update nvs_flash esp_timer esp_hw_support spi_flash board
)

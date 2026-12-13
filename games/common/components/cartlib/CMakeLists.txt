idf_component_register(
    SRCS "cartlib.c"
    INCLUDE_DIRS "include"
    REQUIRES app_update nvs_flash esp_timer esp_hw_support spi_flash board
)

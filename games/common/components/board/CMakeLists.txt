# Board support for the Waveshare ESP32-S3-Touch-AMOLED-1.75C, shared by every game:
# I2C bus, AXP2101 power rails, CO5300 QSPI display, ES8311/ES7210 audio codecs, buttons.
idf_component_register(
    SRCS "board.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2c esp_driver_spi esp_driver_i2s esp_driver_gpio esp_lcd esp_hw_support esp_timer)

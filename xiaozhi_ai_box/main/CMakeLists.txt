idf_component_register(
    SRCS "app_main.c"
    REQUIRES xz_button xz_tft xz_audio
    PRIV_REQUIRES esp_driver_i2s esp_driver_gpio
)
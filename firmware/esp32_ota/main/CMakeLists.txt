idf_component_register(
    SRCS "station_example_main.c" "motor_control.c" "encoder.c" "axis_control.c" "saved_positions.c"
    PRIV_REQUIRES
        esp_wifi
        nvs_flash
        esp_http_client
        esp_https_ota
        bootloader_support
        esp_app_format
        esp_http_server
        esp_driver_gpio
        esp_driver_pcnt
        esp_hw_support
        esp_driver_ledc
        esp_timer
    INCLUDE_DIRS "."
    EMBED_TXTFILES
        "ota_ca.pem"
        "setup_page.html"
)
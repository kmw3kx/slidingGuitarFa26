idf_component_register(
    SRCS "station_example_main.c"
    PRIV_REQUIRES
        esp_wifi
        nvs_flash
        esp_http_client
        esp_https_ota
        bootloader_support
        esp_app_format
        esp_http_server
        esp_driver_gpio
    INCLUDE_DIRS "."
    EMBED_TXTFILES
        "ota_ca.pem"
        "setup_page.html"
)
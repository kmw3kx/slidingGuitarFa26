idf_component_register(
    SRCS "calibration.c" "calibration_store.c" "web/web_calibration.c" "rail_controller.c" "music_scheduler.c" "servo_motion.c" "servo_channel.c" "shared_access.c" "servo_travel.c" "wifi_interfaces.c" "firmware_upload.c" "strum_storage.c" "strum_tuning.c" "excitation.c" "station_example_main.c" "settings.c" "ota_pull.c" "web/web_common.c" "web/web_motor.c" "web/web_servo.c" "web/web_playback.c" "web/web_server.c" "motor_control.c" "encoder.c" "axis_control.c" "saved_positions.c" "midi_link.c" "midi_protocol.c" "../tests/test_midi_protocol.c"
    PRIV_REQUIRES
        esp_wifi
        nvs_flash
        esp_http_client
        app_update
        esp_https_ota
        bootloader_support
        esp_app_format
        esp_http_server
        esp_driver_i2c
        esp_driver_gpio
        esp_driver_uart
        esp_driver_pcnt
        esp_hw_support
        esp_driver_ledc
        esp_timer
    INCLUDE_DIRS "."
    EMBED_TXTFILES
        "ota_ca.pem"
        "calibration_panel.js" "setup_page.html" "strum_panel.js" "shared_access.js" "music_panel.js"
)
set_source_files_properties("../tests/test_midi_protocol.c" PROPERTIES COMPILE_DEFINITIONS MIDI_TEST_EMBEDDED)

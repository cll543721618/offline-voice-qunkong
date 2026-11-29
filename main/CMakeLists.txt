idf_component_register(
    SRCS
        "app_main.cc"
        "adafruit_shim.cc"
        "eyes.cc"
        "motor.cc"
        "config_store.cc"
        "wifi_mgr.cc"
        "cmd.cc"
        "clock_face.cc"
        "web.cc"
        "udp_cmd.cc"
        "asr.cc"
        "ntp_weather.cc"
    INCLUDE_DIRS "."
    REQUIRES
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
        esp_http_server
        esp_driver_uart
        esp_driver_ledc
        esp_driver_gpio
        esp_driver_i2c
        esp_timer
        esp_http_client
        esp_lcd
)

# httpd_uri_t 之类结构体只填前几个字段，关掉这个告警（与其它工程一致）
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)

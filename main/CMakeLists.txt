idf_component_register(
    SRCS
        "main.c"
        "oled.c"
        "wifi_scan.c"
        "packet_sniffer.c"
        "net_scanner.c"
        "auth.c"
        "web_server.c"
    INCLUDE_DIRS "."
    REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_http_server
        esp_driver_i2c
        esp_driver_gpio
        driver
        esp_timer
        lwip
        esp_event
        log
)

# Embed web UI files as binary data
target_add_binary_data(${COMPONENT_LIB} "web/index.html" TEXT)
target_add_binary_data(${COMPONENT_LIB} "web/dashboard.html" TEXT)
target_add_binary_data(${COMPONENT_LIB} "web/style.css" TEXT)
target_add_binary_data(${COMPONENT_LIB} "web/app.js" TEXT)

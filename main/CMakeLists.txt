# Main component CMakeLists.txt

idf_component_register(
    SRCS
        "main.c"
        "wifi_manager.c"
        "packet_receiver.c"
        "firewall.c"
        "forwarder.c"
        "logger_display.c"
        "oled_ssd1306.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        lwip
        driver
        esp_timer
        esp_driver_gpio
)

idf_component_register(SRCS "main.cpp" "wifi_lifecycle.cpp" "wifi_credentials.cpp" "local_console.cpp" "mqtt_settings.cpp" "mqtt_transport.cpp" "mqtt_logic.cpp"
                       INCLUDE_DIRS ""
                       PRIV_REQUIRES console config_store io_driver acquisition block_filter heap esp_event esp_netif esp_wifi esp_driver_uart esp_system esp_hw_support espressif__mqtt mbedtls)

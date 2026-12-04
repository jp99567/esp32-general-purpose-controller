idf_component_register(SRCS "main.cpp" "wifi_lifecycle.cpp" "local_console.cpp" "mqtt_settings.cpp" "provisioning_credentials.cpp"
                       INCLUDE_DIRS ""
                       PRIV_REQUIRES console config_store io_driver acquisition heap esp_event esp_netif esp_wifi esp_driver_uart esp_system esp_hw_support espressif__network_provisioning)

idf_component_register(SRCS "app_config.cpp" "app_config_sdk_check.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES board
                       PRIV_REQUIRES block_filter debounce espressif__cjson esp_driver_ledc soc)

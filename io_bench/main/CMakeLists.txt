idf_component_register(SRCS "main.cpp" "diagnostics.cpp"
                       INCLUDE_DIRS ""
                       PRIV_REQUIRES io_driver app_config acquisition config_store esp_driver_uart heap)

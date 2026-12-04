idf_component_register(SRCS "acquisition.cpp" "acquisition_core.cpp" "io_manager.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES app_config block_filter debounce io_driver freertos
                       PRIV_REQUIRES esp_timer)

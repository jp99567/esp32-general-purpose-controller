idf_component_register(SRCS "app_config.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES board
                       PRIV_REQUIRES block_filter debounce espressif__cjson)

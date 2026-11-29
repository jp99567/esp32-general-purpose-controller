idf_component_register(SRCS "config_store.cpp" "nvs_storage.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES app_config
                       PRIV_REQUIRES nvs_flash)

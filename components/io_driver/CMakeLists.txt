idf_component_register(SRCS "digital.cpp" "pwm.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES app_config freertos
                       PRIV_REQUIRES esp_driver_gpio esp_driver_ledc)

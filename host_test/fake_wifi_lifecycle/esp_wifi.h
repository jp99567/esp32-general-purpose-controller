#pragma once
#include "../fake_console_idf/esp_wifi.h"
struct wifi_init_config_t { int unused; };
struct wifi_event_sta_disconnected_t { unsigned reason; };
#define WIFI_INIT_CONFIG_DEFAULT() wifi_init_config_t{}
enum { WIFI_STORAGE_FLASH, WIFI_MODE_STA };
esp_err_t esp_wifi_init(const wifi_init_config_t *);
esp_err_t esp_wifi_deinit();
esp_err_t esp_wifi_set_storage(int);
esp_err_t esp_wifi_set_mode(int);
esp_err_t esp_wifi_start();
esp_err_t esp_wifi_stop();
esp_err_t esp_wifi_connect();
esp_err_t esp_wifi_restore();

#pragma once
#include "esp_err.h"
#include <cstdint>

enum wifi_auth_mode_t { WIFI_AUTH_OPEN, WIFI_AUTH_WPA2_PSK };
struct wifi_sta_config_t {
    uint8_t ssid[32];
    uint8_t password[64];
    bool bssid_set;
    uint8_t bssid[6];
    uint8_t channel;
    struct { wifi_auth_mode_t authmode; } threshold;
    int preserved;
};
struct wifi_config_t { wifi_sta_config_t sta; };
enum wifi_interface_t { WIFI_IF_STA };
esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t *);
esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t *);

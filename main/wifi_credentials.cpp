#include "wifi_credentials.hpp"

#include "esp_wifi.h"

#include <cstring>

namespace wifi_credentials {
namespace {
void wipe(wifi_config_t &config)
{
    volatile unsigned char *p = reinterpret_cast<volatile unsigned char *>(&config);
    for (size_t i = 0; i < sizeof(config); ++i) p[i] = 0;
}

}

bool valid(const char *ssid, const char *password)
{
    if (!ssid || !password) return false;
    const size_t ssid_length = std::strlen(ssid);
    const size_t password_length = std::strlen(password);
    if (ssid_length == 0 || ssid_length > sizeof(wifi_sta_config_t::ssid)) return false;
    if (password_length == 0) return true;
    if (password_length >= 8 && password_length < sizeof(wifi_sta_config_t::password)) return true;
    if (password_length != sizeof(wifi_sta_config_t::password)) return false;
    for (size_t i = 0; i < password_length; ++i) {
        const char c = password[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

esp_err_t configured(bool &result)
{
    wifi_config_t config{};
    const esp_err_t err = esp_wifi_get_config(WIFI_IF_STA, &config);
    result = err == ESP_OK && config.sta.ssid[0] != 0;
    wipe(config);
    return err;
}

esp_err_t save(const char *ssid, const char *password)
{
    if (!valid(ssid, password)) return ESP_ERR_INVALID_ARG;
    wifi_config_t config{};
    esp_err_t err = esp_wifi_get_config(WIFI_IF_STA, &config);
    if (err == ESP_OK) {
        std::memset(config.sta.ssid, 0, sizeof(config.sta.ssid));
        std::memset(config.sta.password, 0, sizeof(config.sta.password));
        std::memcpy(config.sta.ssid, ssid, std::strlen(ssid));
        std::memcpy(config.sta.password, password, std::strlen(password));
        config.sta.bssid_set = false;
        std::memset(config.sta.bssid, 0, sizeof(config.sta.bssid));
        config.sta.channel = 0;
        if (password[0] == 0) config.sta.threshold.authmode = WIFI_AUTH_OPEN;
        err = esp_wifi_set_config(WIFI_IF_STA, &config);
    }
    wipe(config);
    return err;
}
}

#pragma once

#include "esp_err.h"

namespace wifi_credentials {
bool valid(const char *ssid, const char *password);
esp_err_t configured(bool &result);
esp_err_t save(const char *ssid, const char *password);
}

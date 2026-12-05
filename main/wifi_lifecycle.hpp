#pragma once

#include "esp_err.h"

namespace wifi_lifecycle {
esp_err_t start();
esp_err_t set_credentials(const char *ssid, const char *password);
esp_err_t reset_credentials();
const char *status();
bool has_ip();
}

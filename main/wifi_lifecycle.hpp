#pragma once

#include "esp_err.h"

namespace wifi_lifecycle {
esp_err_t start();
esp_err_t reset_credentials();
const char *status();
}

#pragma once

#include "esp_err.h"

namespace wifi_lifecycle {
esp_err_t start();
const char *status();
}

#pragma once

#include "esp_err.h"

namespace mqtt_settings { struct Settings; }

namespace local_console {
esp_err_t start();
const mqtt_settings::Settings *mqtt_settings_at_startup();
}

#pragma once

#include "esp_err.h"

namespace app_config { struct Configuration; }
namespace acquisition { class IoManager; }
namespace mqtt_settings { struct Settings; }
namespace config_store { class ConfigStore; }

namespace mqtt_transport {
esp_err_t start(const app_config::Configuration &config, acquisition::IoManager &io, const mqtt_settings::Settings &settings,
                config_store::ConfigStore *store = nullptr);
void shutdown();
bool flush_all();
}

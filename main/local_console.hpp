#pragma once

#include "esp_err.h"

#include <string>
#include <string_view>

namespace mqtt_settings { struct Settings; }

namespace local_console {
struct CommandResult {
    std::string response;
    bool reboot = false;
    const char *name = "invalid";
};
CommandResult shared_command(std::string_view text);
esp_err_t start();
const mqtt_settings::Settings *mqtt_settings_at_startup();
}

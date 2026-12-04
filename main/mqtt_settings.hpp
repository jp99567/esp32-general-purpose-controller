#pragma once

#include "config_store.hpp"

#include <string>
#include <string_view>

namespace mqtt_settings {

struct Settings {
    std::string uri;
    std::string username;
    std::string password;
    std::string base_path;
    std::string station;
};

bool valid(const Settings &settings);
bool encode(const Settings &settings, std::string &out);
bool decode(std::string_view input, Settings &settings);
config_store::Storage::ReadResult load(config_store::Storage &storage, Settings &settings);
bool save(config_store::Storage &storage, const Settings &settings);

}

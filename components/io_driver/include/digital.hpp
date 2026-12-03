#pragma once

#include <cstddef>
#include <cstdint>

#include "app_config.hpp"
#include "esp_err.h"

namespace io_driver {

// One owner per configured GPIO set. Initialize once before starting other tasks.
class Digital {
public:
    esp_err_t initialize(const app_config::Configuration &config);
    esp_err_t read(std::size_t pin_index, bool &level) const;
    esp_err_t write(std::size_t pin_index, uint32_t level);

private:
    uint32_t inputs_ = 0;
    uint32_t outputs_ = 0;
    bool attempted_ = false;
    bool ready_ = false;
};

}  // namespace io_driver

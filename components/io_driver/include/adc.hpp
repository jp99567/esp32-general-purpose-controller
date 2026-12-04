#pragma once

#include <cstddef>
#include <cstdint>

#include "app_config.hpp"
#include "esp_err.h"

struct adc_oneshot_unit_ctx_t;

namespace io_driver {

// One boot-lifetime owner. Initialize before other tasks; never destroy while readers are active.
class Adc {
public:
    Adc() = default;
    Adc(const Adc &) = delete;
    Adc &operator=(const Adc &) = delete;
    esp_err_t initialize(const app_config::Configuration &config);
    esp_err_t read(std::size_t pin_index, uint16_t &sample) const;
    esp_err_t close();

private:
    adc_oneshot_unit_ctx_t *unit_ = nullptr;
    uint32_t inputs_ = 0;
    bool attempted_ = false;
    bool ready_ = false;
};

}  // namespace io_driver

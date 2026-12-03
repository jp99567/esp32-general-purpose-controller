#pragma once

#include <cstddef>
#include <cstdint>

#include "app_config.hpp"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace io_driver {

// Exclusive owner of low-speed timer 0 and its channels; initialize once before starting other tasks.
// The instance must outlive all users and remain at the same address. Writes are task-context only.
class Pwm {
public:
    Pwm() = default;
    Pwm(const Pwm &) = delete;
    Pwm &operator=(const Pwm &) = delete;
    esp_err_t initialize(const app_config::Configuration &config);
    esp_err_t write(std::size_t pin_index, uint32_t duty);

private:
    StaticSemaphore_t mutex_storage_{};
    SemaphoreHandle_t mutex_ = nullptr;
    uint8_t channels_[app_config::kPinCount]{};
    uint32_t max_duty_ = 0;
    bool attempted_ = false;
    bool ready_ = false;
};

}  // namespace io_driver

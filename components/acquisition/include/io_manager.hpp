#pragma once

#include "acquisition.hpp"
#include "pwm.hpp"
#include "freertos/semphr.h"

namespace acquisition {

// Initialization precedes all users; output calls are task-context only.
class IoManager {
public:
    IoManager(io_driver::Digital &digital, io_driver::Pwm &pwm, Acquisition &inputs)
        : digital_(digital), pwm_(pwm), inputs_(inputs) {}
    IoManager(const IoManager &) = delete;
    IoManager &operator=(const IoManager &) = delete;
    esp_err_t initialize(const app_config::Configuration &config);
    esp_err_t write(std::size_t pin_index, uint32_t value);
    Snapshot flush() { return inputs_.snapshot(); }

private:
    io_driver::Digital &digital_;
    io_driver::Pwm &pwm_;
    Acquisition &inputs_;
    app_config::Configuration config_{};
    StaticSemaphore_t storage_{};
    SemaphoreHandle_t mutex_ = nullptr;
    bool attempted_ = false;
};

}  // namespace acquisition

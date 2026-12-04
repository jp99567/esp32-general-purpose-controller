#pragma once

#include "acquisition_core.hpp"
#include "adc.hpp"
#include "digital.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace acquisition {

// Initialize and start once before concurrent use; the owner and drivers live for the task's lifetime.
class Acquisition {
public:
    Acquisition(io_driver::Digital &digital, io_driver::Adc &adc) : digital_(digital), adc_(adc) {}
    Acquisition(const Acquisition &) = delete;
    Acquisition &operator=(const Acquisition &) = delete;
    esp_err_t initialize(const app_config::Configuration &config);
    esp_err_t start();
    Snapshot snapshot();
    TaskHandle_t task_handle() const { return task_; }
#if CONFIG_M2_BENCH_DIAGNOSTICS
    void inject_delay_once(TickType_t ticks);
#endif

private:
    static void task_entry(void *arg);
    void run();
    void publish();
    Core core_;
    io_driver::Digital &digital_;
    io_driver::Adc &adc_;
    app_config::Configuration config_{};
    portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot snapshot_{};
    uint64_t overruns_ = 0;
    uint64_t errors_ = 0;
    TickType_t interval_ = 0;
    TaskHandle_t task_ = nullptr;
    bool attempted_ = false;
    bool initialized_ = false;
#if CONFIG_M2_BENCH_DIAGNOSTICS
    TickType_t inject_ticks_ = 0;
    int64_t previous_scan_us_ = 0;
    uint64_t scans_ = 0;
    uint64_t min_period_us_ = 0;
    uint64_t max_period_us_ = 0;
    std::array<uint64_t, app_config::kPinCount> adc_samples_{};
    std::array<uint64_t, app_config::kPinCount> adc_results_{};
#endif
};

}  // namespace acquisition

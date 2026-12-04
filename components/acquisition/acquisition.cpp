#include "acquisition.hpp"

#include <limits>
#include <type_traits>

#if CONFIG_M2_BENCH_DIAGNOSTICS
#include "esp_timer.h"
#endif

namespace acquisition {

static_assert(CONFIG_FREERTOS_HZ == 100);
static_assert(sizeof(TickType_t) == sizeof(uint32_t) && std::is_unsigned_v<TickType_t>);
static_assert(app_config::scan_interval_ticks(app_config::kMaxScanIntervalMs) < (uint64_t{1} << 31));

esp_err_t Acquisition::initialize(const app_config::Configuration &config)
{
    if (attempted_) return ESP_ERR_INVALID_STATE;
    attempted_ = true;
    if (config.scan_interval_ms == 0 || config.scan_interval_ms > app_config::kMaxScanIntervalMs ||
        config.scan_interval_ms % 10 != 0 || !core_.initialize(config)) return ESP_ERR_INVALID_ARG;
    config_ = config;
    interval_ = app_config::scan_interval_ticks(config.scan_interval_ms);
    snapshot_ = core_.snapshot();
    initialized_ = true;
    return ESP_OK;
}

esp_err_t Acquisition::start()
{
    if (!initialized_ || task_) return ESP_ERR_INVALID_STATE;
    if (xTaskCreate(task_entry, "acquisition", 4096, this, 5, &task_) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}

Snapshot Acquisition::snapshot()
{
    taskENTER_CRITICAL(&lock_);
    const Snapshot copy = snapshot_;
    taskEXIT_CRITICAL(&lock_);
    return copy;
}

void Acquisition::publish()
{
    Snapshot next = core_.snapshot();
    next.overruns = overruns_;
    next.read_errors = errors_;
#if CONFIG_M2_BENCH_DIAGNOSTICS
    next.scans = scans_;
    next.min_period_us = min_period_us_;
    next.max_period_us = max_period_us_;
    next.adc_samples = adc_samples_;
    next.adc_results = adc_results_;
#endif
    taskENTER_CRITICAL(&lock_);
    snapshot_ = next;
    taskEXIT_CRITICAL(&lock_);
}

void Acquisition::task_entry(void *arg) { static_cast<Acquisition *>(arg)->run(); }

#if CONFIG_M2_BENCH_DIAGNOSTICS
void Acquisition::inject_delay_once(TickType_t ticks)
{
    taskENTER_CRITICAL(&lock_);
    inject_ticks_ = ticks;
    taskEXIT_CRITICAL(&lock_);
}
#endif

void Acquisition::run()
{
    TickType_t anchor = xTaskGetTickCount();
    for (;;) {
        const auto skip = skip_elapsed(anchor, xTaskGetTickCount(), interval_);
        anchor = skip.anchor;
        overruns_ += skip.skipped;
        if (xTaskDelayUntil(&anchor, interval_) != pdTRUE) {
            ++overruns_;
            publish();
            continue;
        }
#if CONFIG_M2_BENCH_DIAGNOSTICS
        const int64_t now = esp_timer_get_time();
        if (scans_ > 0) {
            const uint64_t period = static_cast<uint64_t>(now - previous_scan_us_);
            if (min_period_us_ == 0 || period < min_period_us_) min_period_us_ = period;
            if (period > max_period_us_) max_period_us_ = period;
        }
        previous_scan_us_ = now;
        ++scans_;
#endif
        for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
            const auto &pin = config_.pins[i];
            if (!pin.used) continue;
            if (pin.function == board::Function::Adc) {
                uint16_t sample;
                if (adc_.read(i, sample) == ESP_OK) {
                    const bool completed = core_.adc_sample(i, sample);
#if CONFIG_M2_BENCH_DIAGNOSTICS
                    ++adc_samples_[i];
                    if (completed) ++adc_results_[i];
#else
                    (void)completed;
#endif
                } else ++errors_;
            } else if (pin.function == board::Function::DigitalInput) {
                bool level;
                if (digital_.read(i, level) == ESP_OK) core_.digital_sample(i, level);
                else ++errors_;
            }
        }
        publish();
#if CONFIG_M2_BENCH_DIAGNOSTICS
        taskENTER_CRITICAL(&lock_);
        const TickType_t delay = inject_ticks_;
        inject_ticks_ = 0;
        taskEXIT_CRITICAL(&lock_);
        if (delay) vTaskDelay(delay);
#endif
    }
}

}  // namespace acquisition

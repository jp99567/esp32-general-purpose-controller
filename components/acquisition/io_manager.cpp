#include "io_manager.hpp"

namespace acquisition {

esp_err_t IoManager::initialize(const app_config::Configuration &config)
{
    if (attempted_) return ESP_ERR_INVALID_STATE;
    attempted_ = true;
    if (app_config::check_pwm_pair(config.pwm.frequency_hz, config.pwm.resolution_bits) != app_config::PwmPairStatus::Ok) {
        return ESP_ERR_INVALID_ARG;
    }
    config_ = config;
    mutex_ = xSemaphoreCreateMutexStatic(&storage_);
    return mutex_ ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t IoManager::write(std::size_t pin_index, uint32_t value)
{
    if (!mutex_) return ESP_ERR_INVALID_STATE;
    if (pin_index >= app_config::kPinCount) return ESP_ERR_INVALID_ARG;
    const auto &pin = config_.pins[pin_index];
    if (!pin.used) return ESP_ERR_INVALID_ARG;
    if (pin.function == board::Function::DigitalOutput) {
        if (value > 1) return ESP_ERR_INVALID_ARG;
    } else if (pin.function == board::Function::Pwm) {
        if (value >= (uint32_t{1} << config_.pwm.resolution_bits)) return ESP_ERR_INVALID_ARG;
    } else {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(mutex_, portMAX_DELAY) != pdTRUE) return ESP_ERR_INVALID_STATE;
    const esp_err_t err = pin.function == board::Function::Pwm ? pwm_.write(pin_index, value) : digital_.write(pin_index, value);
    if (xSemaphoreGive(mutex_) != pdTRUE) return ESP_ERR_INVALID_STATE;
    return err;
}

}  // namespace acquisition

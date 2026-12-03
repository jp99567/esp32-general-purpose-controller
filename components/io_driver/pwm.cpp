#include "pwm.hpp"

#include "driver/ledc.h"

namespace io_driver {

esp_err_t Pwm::initialize(const app_config::Configuration &config)
{
    if (attempted_) return ESP_ERR_INVALID_STATE;
    attempted_ = true;
    if (app_config::check_pwm_pair(config.pwm.frequency_hz, config.pwm.resolution_bits) != app_config::PwmPairStatus::Ok) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint32_t max_duty = (uint32_t{1} << config.pwm.resolution_bits) - 1;
    std::size_t count = 0;
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used || pin.function != board::Function::Pwm) continue;
        if (board::check_function(board::kPins[i], pin.function) != board::Status::Ok ||
            pin.initial_value > max_duty || ++count > app_config::kMaxPwmChannels) return ESP_ERR_INVALID_ARG;
    }
    if (count == 0) {
        ready_ = true;
        return ESP_OK;
    }
    mutex_ = xSemaphoreCreateMutexStatic(&mutex_storage_);
    if (mutex_ == nullptr) return ESP_ERR_NO_MEM;

    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.timer_num = LEDC_TIMER_0;
    timer.duty_resolution = static_cast<ledc_timer_bit_t>(config.pwm.resolution_bits);
    timer.freq_hz = config.pwm.frequency_hz;
    timer.clk_cfg = LEDC_USE_APB_CLK;
    esp_err_t err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;
    uint8_t channel = 0;
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used || pin.function != board::Function::Pwm) continue;
        ledc_channel_config_t settings{};
        settings.gpio_num = board::kPins[i].gpio;
        settings.speed_mode = LEDC_LOW_SPEED_MODE;
        settings.channel = static_cast<ledc_channel_t>(channel);
        settings.timer_sel = LEDC_TIMER_0;
        settings.duty = pin.initial_value;
        err = ledc_channel_config(&settings);
        if (err != ESP_OK) return err;
        channels_[i] = ++channel;  // zero means no PWM channel
    }
    max_duty_ = max_duty;
    ready_ = true;
    return ESP_OK;
}

esp_err_t Pwm::write(std::size_t pin_index, uint32_t duty)
{
    if (!ready_) return ESP_ERR_INVALID_STATE;
    if (pin_index >= app_config::kPinCount || channels_[pin_index] == 0 || duty > max_duty_) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) != pdTRUE) return ESP_ERR_INVALID_STATE;
    const auto channel = static_cast<ledc_channel_t>(channels_[pin_index] - 1);
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, channel);
    if (xSemaphoreGive(mutex_) != pdTRUE) return ESP_ERR_INVALID_STATE;
    return err;
}

}  // namespace io_driver

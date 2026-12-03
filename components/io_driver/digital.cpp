#include "digital.hpp"

#include "driver/gpio.h"

namespace io_driver {

esp_err_t Digital::initialize(const app_config::Configuration &config)
{
    if (attempted_) return ESP_ERR_INVALID_STATE;
    attempted_ = true;
    uint32_t inputs = 0;
    uint32_t outputs = 0;
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used || (pin.function != board::Function::DigitalInput && pin.function != board::Function::DigitalOutput)) continue;
        if (board::check_function(board::kPins[i], pin.function) != board::Status::Ok) return ESP_ERR_INVALID_ARG;
        if (pin.function == board::Function::DigitalInput) {
            if ((pin.pull != board::Pull::None && pin.pull != board::Pull::Up && pin.pull != board::Pull::Down) ||
                board::check_pull(board::kPins[i], pin.pull) != board::Status::Ok) return ESP_ERR_INVALID_ARG;
            inputs |= uint32_t{1} << i;
        } else {
            if (pin.initial_value > 1) return ESP_ERR_INVALID_ARG;
            outputs |= uint32_t{1} << i;
        }
    }

    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const uint32_t bit = uint32_t{1} << i;
        if (!(bit & (inputs | outputs))) continue;
        const auto &pin = config.pins[i];
        const auto gpio = static_cast<gpio_num_t>(board::kPins[i].gpio);
        if (bit & outputs) {
            const esp_err_t err = gpio_set_level(gpio, pin.initial_value);
            if (err != ESP_OK) return err;
        }
        gpio_config_t settings{};
        settings.pin_bit_mask = uint64_t{1} << board::kPins[i].gpio;
        settings.mode = (bit & inputs) ? GPIO_MODE_INPUT : GPIO_MODE_OUTPUT;
        settings.pull_up_en = pin.function == board::Function::DigitalInput && pin.pull == board::Pull::Up
                                  ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
        settings.pull_down_en = pin.function == board::Function::DigitalInput && pin.pull == board::Pull::Down
                                    ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
        settings.intr_type = GPIO_INTR_DISABLE;
        const esp_err_t err = gpio_config(&settings);
        if (err != ESP_OK) return err;
    }
    inputs_ = inputs;
    outputs_ = outputs;
    ready_ = true;
    return ESP_OK;
}

esp_err_t Digital::read(std::size_t pin_index, bool &level) const
{
    if (!ready_) return ESP_ERR_INVALID_STATE;
    if (pin_index >= app_config::kPinCount || !(inputs_ & (uint32_t{1} << pin_index))) return ESP_ERR_INVALID_ARG;
    level = gpio_get_level(static_cast<gpio_num_t>(board::kPins[pin_index].gpio)) != 0;
    return ESP_OK;
}

esp_err_t Digital::write(std::size_t pin_index, uint32_t level)
{
    if (!ready_) return ESP_ERR_INVALID_STATE;
    if (pin_index >= app_config::kPinCount || !(outputs_ & (uint32_t{1} << pin_index)) || level > 1) return ESP_ERR_INVALID_ARG;
    return gpio_set_level(static_cast<gpio_num_t>(board::kPins[pin_index].gpio), level);
}

}  // namespace io_driver

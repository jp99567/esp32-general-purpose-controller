#include "adc.hpp"

#include "esp_adc/adc_oneshot.h"

namespace io_driver {
namespace {
bool attenuation(app_config::AdcAttenuation value, adc_atten_t &result)
{
    switch (value) {
    case app_config::AdcAttenuation::Db0: result = ADC_ATTEN_DB_0; return true;
    case app_config::AdcAttenuation::Db2_5: result = ADC_ATTEN_DB_2_5; return true;
    case app_config::AdcAttenuation::Db6: result = ADC_ATTEN_DB_6; return true;
    case app_config::AdcAttenuation::Db12: result = ADC_ATTEN_DB_12; return true;
    }
    return false;
}
}

esp_err_t Adc::initialize(const app_config::Configuration &config)
{
    if (attempted_) return ESP_ERR_INVALID_STATE;
    attempted_ = true;
    uint32_t inputs = 0;
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used || pin.function != board::Function::Adc) continue;
        adc_atten_t unused;
        if (board::check_function(board::kPins[i], pin.function) != board::Status::Ok ||
            !attenuation(pin.attenuation, unused)) return ESP_ERR_INVALID_ARG;
        inputs |= uint32_t{1} << i;
    }
    if (inputs) {
        adc_oneshot_unit_init_cfg_t unit_config{};
        unit_config.unit_id = ADC_UNIT_1;
        unit_config.ulp_mode = ADC_ULP_MODE_DISABLE;
        esp_err_t err = adc_oneshot_new_unit(&unit_config, &unit_);
        if (err != ESP_OK) return err;
        for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
            if (!(inputs & (uint32_t{1} << i))) continue;
            adc_oneshot_chan_cfg_t channel_config{};
            channel_config.bitwidth = ADC_BITWIDTH_12;
            (void)attenuation(config.pins[i].attenuation, channel_config.atten);
            err = adc_oneshot_config_channel(unit_, static_cast<adc_channel_t>(board::kPins[i].adc1_channel), &channel_config);
            if (err != ESP_OK) {
                const esp_err_t cleanup = adc_oneshot_del_unit(unit_);
                if (cleanup == ESP_OK) unit_ = nullptr;
                return cleanup == ESP_OK ? err : cleanup;
            }
        }
    }
    inputs_ = inputs;
    ready_ = true;
    return ESP_OK;
}

esp_err_t Adc::read(std::size_t pin_index, uint16_t &sample) const
{
    if (!ready_) return ESP_ERR_INVALID_STATE;
    if (pin_index >= app_config::kPinCount || !(inputs_ & (uint32_t{1} << pin_index))) return ESP_ERR_INVALID_ARG;
    int raw = 0;
    const esp_err_t err = adc_oneshot_read(unit_, static_cast<adc_channel_t>(board::kPins[pin_index].adc1_channel), &raw);
    if (err != ESP_OK) return err;
    if (raw < 0 || raw > 4095) return ESP_ERR_INVALID_STATE;
    sample = static_cast<uint16_t>(raw);
    return ESP_OK;
}

esp_err_t Adc::close()
{
    ready_ = false;
    inputs_ = 0;
    if (!unit_) return ESP_OK;
    const esp_err_t err = adc_oneshot_del_unit(unit_);
    if (err == ESP_OK) unit_ = nullptr;
    return err;
}

}  // namespace io_driver

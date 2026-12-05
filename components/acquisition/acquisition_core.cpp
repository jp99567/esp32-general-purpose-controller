#include "acquisition_core.hpp"

namespace acquisition {

bool Core::initialize(const app_config::Configuration &config)
{
    if (attempted_) return false;
    attempted_ = true;
    filter_index_.fill(-1);
    std::size_t count = 0;
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used) continue;
        if (pin.function == board::Function::Adc) {
            if (board::check_function(board::kPins[i], pin.function) != board::Status::Ok ||
                !block_filter::normalize_median_length(pin.median_length) || pin.median_length % 2 == 0 ||
                !block_filter::validate_average_length(pin.average_length) || count == filters_.size()) return false;
            filter_index_[i] = static_cast<int8_t>(count);
            filters_[count++].emplace(pin.median_length, pin.average_length);
            snapshot_.inputs |= uint32_t{1} << i;
        } else if (pin.function == board::Function::DigitalInput) {
            if (board::check_function(board::kPins[i], pin.function) != board::Status::Ok ||
                !debounce::validate_debounce_scans(pin.debounce_scans)) return false;
            debouncers_[i].emplace(pin.debounce_scans);
            snapshot_.inputs |= uint32_t{1} << i;
            snapshot_.valid |= uint32_t{1} << i;
        }
    }
    return true;
}

bool Core::adc_sample(std::size_t pin, uint16_t value)
{
    if (pin >= app_config::kPinCount || filter_index_[pin] < 0 || value > 4095) return false;
    auto &filter = *filters_[static_cast<std::size_t>(filter_index_[pin])];
    if (!filter.add_sample(value)) return false;
    snapshot_.values[pin] = filter.latest();
    snapshot_.valid |= uint32_t{1} << pin;
    return true;
}

void Core::digital_sample(std::size_t pin, bool value)
{
    if (pin >= app_config::kPinCount || !debouncers_[pin]) return;
    auto &debouncer = *debouncers_[pin];
    debouncer.update(value);
    snapshot_.values[pin] = debouncer.state() ? 1 : 0;
}

}  // namespace acquisition

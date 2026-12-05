#include "mqtt_logic.hpp"

#include <limits>

namespace mqtt_logic {
bool parse_value(std::string_view text, uint32_t &value)
{
    if (text.empty() || text.size() > 10) return false;
    uint32_t result = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        const uint32_t digit = static_cast<uint32_t>(c - '0');
        if (result > (std::numeric_limits<uint32_t>::max() - digit) / 10) return false;
        result = result * 10 + digit;
    }
    value = result;
    return true;
}

Publications::Publications(const app_config::Configuration &config)
{
    inflight_.fill(-1);
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        const auto &pin = config.pins[i];
        if (!pin.used || (pin.function != board::Function::Adc && pin.function != board::Function::DigitalInput)) continue;
        trackers_[i].emplace(pin.function == board::Function::Adc ? pin.threshold : 0);
        input_mask_ |= uint32_t{1} << i;
    }
}

void Publications::reconnect()
{
    inflight_.fill(-1);
    pending_flush_ = input_mask_;
    verify_flush_ = 0;
}

void Publications::flush_all()
{
    pending_flush_ |= input_mask_;
}

void Publications::reconcile(std::size_t pin, uint16_t value)
{
    if (pin >= trackers_.size() || !trackers_[pin] || inflight_[pin] != -1) return;
    const uint32_t bit = uint32_t{1} << pin;
    if ((verify_flush_ & bit) && trackers_[pin]->baseline() == value) verify_flush_ &= ~bit;
}

bool Publications::should_send(std::size_t pin, uint16_t value) const
{
    if (pin >= trackers_.size() || !trackers_[pin] || inflight_[pin] != -1) return false;
    const uint32_t bit = uint32_t{1} << pin;
    return (pending_flush_ & bit) || ((verify_flush_ & bit) && trackers_[pin]->baseline() != value) ||
           trackers_[pin]->should_publish(value);
}

void Publications::accepted(std::size_t pin, uint16_t value, int message_id)
{
    if (pin >= trackers_.size() || !trackers_[pin] || message_id < 0) return;
    trackers_[pin]->accepted(value);
    inflight_[pin] = message_id;
    const uint32_t bit = uint32_t{1} << pin;
    if (pending_flush_ & bit) verify_flush_ |= bit;
    pending_flush_ &= ~bit;
}

void Publications::acknowledged(int message_id)
{
    for (auto &id : inflight_) if (id == message_id) id = -1;
}
}

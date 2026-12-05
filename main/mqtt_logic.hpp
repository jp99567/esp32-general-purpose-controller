#pragma once

#include "app_config.hpp"
#include "publication.hpp"

#include <array>
#include <optional>
#include <string_view>

namespace mqtt_logic {

bool parse_value(std::string_view text, uint32_t &value);

class Publications {
public:
    explicit Publications(const app_config::Configuration &config);
    void reconnect();
    void flush_all();
    void reconcile(std::size_t pin, uint16_t value);
    bool should_send(std::size_t pin, uint16_t value) const;
    void accepted(std::size_t pin, uint16_t value, int message_id);
    void acknowledged(int message_id);
    bool flushing() const { return pending_flush_ != 0; }
    bool inflight(std::size_t pin) const { return inflight_[pin] != -1; }

private:
    std::array<std::optional<block_filter::PublicationTracker>, app_config::kPinCount> trackers_{};
    std::array<int, app_config::kPinCount> inflight_{};
    uint32_t input_mask_ = 0;
    uint32_t pending_flush_ = 0;
    uint32_t verify_flush_ = 0;
};
}

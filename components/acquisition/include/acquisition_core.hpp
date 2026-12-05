#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "sdkconfig.h"
#include "app_config.hpp"
#include "block_filter.hpp"
#include "debounce.hpp"

namespace acquisition {

struct Snapshot {
    std::array<uint16_t, app_config::kPinCount> values{};
    uint32_t inputs = 0;
    uint32_t valid = 0;
    uint64_t overruns = 0;
    uint64_t read_errors = 0;
#if CONFIG_M2_BENCH_DIAGNOSTICS
    uint64_t scans = 0;
    uint64_t min_period_us = 0;
    uint64_t max_period_us = 0;
    std::array<uint64_t, app_config::kPinCount> adc_samples{};
    std::array<uint64_t, app_config::kPinCount> adc_results{};
#endif
};

// Unsigned tick subtraction handles one wrap; the caller must run at least once per full tick cycle.
struct SkipResult {
    uint32_t anchor;
    uint32_t skipped;
};
constexpr SkipResult skip_elapsed(uint32_t anchor, uint32_t now, uint32_t interval)
{
    const uint32_t skipped = (now - anchor) / interval;
    return {anchor + static_cast<uint32_t>(static_cast<uint64_t>(skipped) * interval), skipped};
}

class Core {
public:
    bool initialize(const app_config::Configuration &config);
    bool adc_sample(std::size_t pin, uint16_t value);
    void digital_sample(std::size_t pin, bool value);
    const Snapshot &snapshot() const { return snapshot_; }

private:
    std::array<std::optional<block_filter::BlockFilter>, board::kAdc1ChannelCount> filters_{};
    std::array<std::optional<debounce::Debounce>, app_config::kPinCount> debouncers_{};
    std::array<int8_t, app_config::kPinCount> filter_index_{};
    Snapshot snapshot_{};
    bool attempted_ = false;
};

}  // namespace acquisition

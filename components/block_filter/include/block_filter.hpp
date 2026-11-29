#pragma once

// ADC block filter (PLAN §2.2): the median of each non-overlapping block of N raw samples, then the truncating
// integer average of each non-overlapping group of M medians. One instance per ADC channel, no shared state.
// Platform-independent C++20: no ESP-IDF headers, no time input, no allocation (DECISIONS.md C-001, C-006, C-037, C-038).

#include <cstdint>

namespace block_filter {

inline constexpr uint8_t kMaxMedianLength = 255;

class BlockFilter {
public:
    // Preconditions, established by the configuration validation and normalization (M1.2), not checked here:
    // median_length is odd and 1..255, average_length is 1..65535.
    BlockFilter(uint8_t median_length, uint16_t average_length);

    // Feeds one raw sample (a valid 12-bit value, 0..4095). Returns true exactly when this sample completes a
    // result, i.e. on sample N x M of each cycle; the new value is then returned by latest().
    bool add_sample(uint16_t raw);

    // Latest completed result, 0 until the first one. Never reports a partial block or group.
    uint16_t latest() const { return latest_; }

private:
    uint16_t samples_[kMaxMedianLength] = {};
    uint32_t sum_ = 0;
    uint16_t medians_in_group_ = 0;
    uint16_t latest_ = 0;
    uint8_t median_length_;
    uint8_t samples_in_block_ = 0;
    uint16_t average_length_;
};

}  // namespace block_filter

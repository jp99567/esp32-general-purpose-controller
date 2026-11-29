#pragma once

// ADC block filter (PLAN §2.2): the median of each non-overlapping block of N raw samples, then the truncating
// integer average of each non-overlapping group of M medians. One instance per ADC channel, no shared state.
// Platform-independent C++20: no ESP-IDF headers, no time input, no allocation (DECISIONS.md C-001, C-006, C-037, C-038).

#include <cstdint>
#include <limits>
#include <optional>

namespace block_filter {

inline constexpr uint8_t kMaxMedianLength = 255;
inline constexpr int64_t kMaxAverageLength = 65535;
inline constexpr int64_t kMaxThreshold = 2147483646;  // INT_MAX - 1: cJSON saturates larger values to INT_MAX (C-048)
inline constexpr uint32_t kDefaultThreshold = 0;

static_assert(kMaxThreshold == std::numeric_limits<int>::max() - 1);

// Parameter validation (PLAN §2.2; DECISIONS.md C-002, C-003, C-004, C-048). Inputs are taken as int64_t and range-checked
// before any narrowing, so a value that would wrap into the valid range (257, 65537, 2^32 + 1, -255, ...) is rejected.
// std::nullopt means rejected: nothing is clamped or rounded. The JSON number -> integer step belongs to M1.5.

// Median length N: 1..255. An even N is increased by one after the range check (254 -> 255). The result is odd.
constexpr std::optional<uint8_t> normalize_median_length(int64_t n)
{
    if (n < 1 || n > kMaxMedianLength) {
        return std::nullopt;
    }
    return static_cast<uint8_t>(n % 2 == 0 ? n + 1 : n);
}

// Average length M: 1..65535.
constexpr std::optional<uint16_t> validate_average_length(int64_t m)
{
    if (m < 1 || m > kMaxAverageLength) {
        return std::nullopt;
    }
    return static_cast<uint16_t>(m);
}

// Publication threshold H: 0..2,147,483,646; kDefaultThreshold (0) applies when the field is absent.
constexpr std::optional<uint32_t> validate_threshold(int64_t h)
{
    if (h < 0 || h > kMaxThreshold) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(h);
}

class BlockFilter {
public:
    // Preconditions, not checked here: median_length is odd and 1..255, average_length is 1..65535. The values
    // returned by normalize_median_length() and validate_average_length() satisfy them.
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

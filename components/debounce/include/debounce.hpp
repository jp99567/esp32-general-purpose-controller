#pragma once

// Digital input debounce (PLAN §2.3; DECISIONS.md C-007, C-044, C-048). One instance per input, scan-count based, no time input.
// A new state is reported after `required_scans` consecutive scans of the same differing raw value; a raw value equal to the
// reported state restarts the count. The reported state starts at 0. Platform-independent C++20, no allocation.

#include <cstdint>
#include <limits>
#include <optional>

namespace debounce {

inline constexpr int64_t kMaxScans = std::numeric_limits<int>::max() - 1;  // INT_MAX - 1: cJSON saturates larger values to INT_MAX (C-048)

// debounce_scans: 1..2,147,483,646 (1 = immediate acceptance). The input is range-checked as int64_t before narrowing.
constexpr std::optional<uint32_t> validate_debounce_scans(int64_t scans)
{
    if (scans < 1 || scans > kMaxScans) {
        return std::nullopt;
    }
    return static_cast<uint32_t>(scans);
}

class Debounce {
public:
    // required_scans: 1..kMaxScans (use validate_debounce_scans()); 0 behaves like 1.
    explicit Debounce(uint32_t required_scans);

    // Feeds one scan of the raw input. Returns true when the reported state changed on this scan.
    bool update(bool raw);

    // Current debounced state; this is also the value a flush reports. Changes nothing.
    bool state() const { return state_; }

private:
    uint32_t required_;
    uint32_t count_ = 0;  // consecutive scans of the pending candidate; never exceeds required_
    bool state_ = false;
};

}  // namespace debounce

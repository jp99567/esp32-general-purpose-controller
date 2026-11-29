#pragma once

// ADC publication threshold and baseline tracking (PLAN §2.2; DECISIONS.md C-004, C-006). One instance per ADC channel.
// The baseline is the last value whose publication was accepted for delivery; it starts at 0. Platform-independent C++20,
// no MQTT, no time, no allocation. MQTT integration is M4.

#include <cstdint>

namespace block_filter {

class PublicationTracker {
public:
    // threshold: H, as returned by validate_threshold() (0..2,147,483,646).
    explicit PublicationTracker(uint32_t threshold);

    // True when abs(new_value - baseline) > H (strict: equality does not publish). Never changes the baseline.
    bool should_publish(uint16_t new_value) const;

    // The caller reports that the publication of `value` was accepted for delivery; only then does the baseline move.
    // A failed enqueue is simply not reported. A flush reports the filter's latest() the same way, after bypassing
    // should_publish().
    void accepted(uint16_t value) { baseline_ = value; }

    uint16_t baseline() const { return baseline_; }

private:
    uint32_t threshold_;
    uint16_t baseline_ = 0;
};

}  // namespace block_filter

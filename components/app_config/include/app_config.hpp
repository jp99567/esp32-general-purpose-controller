#pragma once

// Application configuration, schema v1 (PLAN §5; DECISIONS.md C-038 to C-048, P-026): parse, validate and normalize the JSON
// configuration with cJSON, reusing the board capability checks and the filter/debounce validators. Pure logic, no hardware.
// Persistence (NVS) is M1.6; MQTT transport is M5.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "board.hpp"

namespace app_config {

inline constexpr std::size_t kMaxJsonBytes = 8192;  // incoming and normalized JSON, text bytes (C-041)
inline constexpr std::size_t kMaxNameLength = 32;
inline constexpr int64_t kMaxScanIntervalMs = 2147483640;  // largest multiple of 10 not above INT_MAX - 1 (P-026 (4))
inline constexpr int64_t kMaxPwmFrequencyHz = 40000000;
inline constexpr int64_t kMaxPwmResolutionBits = 20;
inline constexpr uint32_t kDefaultScanIntervalMs = 10;
inline constexpr uint32_t kDefaultPwmFrequencyHz = 1000;
inline constexpr uint8_t kDefaultPwmResolutionBits = 10;
inline constexpr std::size_t kPinCount = sizeof(board::kPins) / sizeof(board::kPins[0]);

// LEDC resource limits (DECISIONS.md C-049, V-020, V-024): low-speed mode only, fixed 80 MHz APB source clock.
// All PWM pins use one shared low-speed timer and the ESP32 has 8 low-speed channels.
// app_config_sdk_check.cpp checks the channel limit against the installed SDK in the target build.
inline constexpr std::size_t kMaxPwmChannels = 8;
inline constexpr uint64_t kLedcSourceClockHz = 80000000;
inline constexpr uint64_t kLedcDividerMin = 256;      // driver: a divider of 255 or less is invalid (LEDC_LL_FRACTIONAL_MAX)
inline constexpr uint64_t kLedcDividerMax = 0x3FFFF;  // driver: LEDC_TIMER_DIV_NUM_MAX

enum class PwmPairStatus : uint8_t {
    Ok,
    TooFast,  // frequency x 2^resolution is too high for the 80 MHz clock: reduce frequency_hz or resolution_bits
    TooSlow,  // frequency x 2^resolution is too low for the divider range: increase frequency_hz or resolution_bits
};

enum class AdcAttenuation : uint8_t { Db0, Db2_5, Db6, Db12 };

// The driver's achievability rule for a low-speed timer on the APB clock, in 64-bit arithmetic (ledc.c computes
// freq_hz * precision in 32 bits and can wrap, so pairs are rejected here before the driver is ever called):
// divider = ((80,000,000 << 8) + f * 2^bits / 2) / (f * 2^bits) must be in 256..0x3FFFF, i.e. 78,126 <= f * 2^bits <= 80,156,555.
// Inputs outside 1..40,000,000 Hz / 1..20 bits are not valid and are reported as TooFast.
constexpr PwmPairStatus check_pwm_pair(uint32_t frequency_hz, uint8_t resolution_bits)
{
    if (frequency_hz == 0 || frequency_hz > kMaxPwmFrequencyHz || resolution_bits < 1 ||
        resolution_bits > kMaxPwmResolutionBits) {
        return PwmPairStatus::TooFast;
    }
    const uint64_t counts_per_second = static_cast<uint64_t>(frequency_hz) << resolution_bits;
    const uint64_t divider = ((kLedcSourceClockHz << 8) + counts_per_second / 2) / counts_per_second;
    if (divider < kLedcDividerMin) {
        return PwmPairStatus::TooFast;
    }
    return divider > kLedcDividerMax ? PwmPairStatus::TooSlow : PwmPairStatus::Ok;
}

// scan_interval_ms: a request of 1..2,147,483,640 is rounded up to the next multiple of 10 (exact multiples are kept).
// The input is the integer read from cJSON (valueint); the rounding is done in 64-bit. nullopt = rejected.
constexpr std::optional<uint32_t> round_scan_interval_ms(int64_t requested)
{
    if (requested < 1 || requested > kMaxScanIntervalMs) {
        return std::nullopt;
    }
    return static_cast<uint32_t>((requested + 9) / 10 * 10);
}

// Ticks of the 100 Hz FreeRTOS tick (the CONFIG_FREERTOS_HZ == 100 build check belongs to M2.5): no multiplication, no overflow.
constexpr uint32_t scan_interval_ticks(uint32_t scan_interval_ms) { return scan_interval_ms / 10; }

// Logical name syntax (C-039): case-sensitive ASCII [A-Za-z0-9_-]{1,32}. Also used for the station name and base-path segments.
bool is_valid_name_syntax(std::string_view name);
// The exact names availability, config, request and response are reserved for logical I/O names.
bool is_reserved_name(std::string_view name);

struct PinConfig {
    bool used = false;
    board::Function function = board::Function::DigitalInput;
    char name[kMaxNameLength + 1] = {};
    uint8_t median_length = 0;      // adc: normalized (odd)
    uint16_t average_length = 0;    // adc
    uint32_t threshold = 0;         // adc: H
    AdcAttenuation attenuation = AdcAttenuation::Db12;  // adc
    uint32_t debounce_scans = 0;    // digital_input
    board::Pull pull = board::Pull::None;  // digital_input
    uint32_t initial_value = 0;     // digital_output (0/1), pwm (0 .. 2^shared bits - 1)
};

struct PwmSettings {
    uint32_t frequency_hz = kDefaultPwmFrequencyHz;
    uint8_t resolution_bits = kDefaultPwmResolutionBits;
};

struct Configuration {
    uint32_t scan_interval_ms = kDefaultScanIntervalMs;  // effective (rounded) interval
    PwmSettings pwm;
    PinConfig pins[kPinCount];                           // indexed like board::kPins; unused entries have used == false
};

// The built-in safe configuration: 10 ms scan interval, no pins (C-028).
Configuration empty_configuration();

// Compact, deterministic JSON of a validated configuration (pins in board table order, fixed key order, every default and
// effective value written out). nullopt when the text would exceed kMaxJsonBytes.
std::optional<std::string> serialize(const Configuration &config);

struct ParseResult {
    bool ok = false;
    std::string error;       // specific message when !ok
    Configuration config;    // valid only when ok
    std::string normalized;  // serialize(config) when ok, empty otherwise
};

// Validates a complete replacement configuration. The whole configuration is rejected on the first error. Input larger than
// kMaxJsonBytes is rejected before anything is parsed or copied.
ParseResult parse(std::string_view json);

}  // namespace app_config

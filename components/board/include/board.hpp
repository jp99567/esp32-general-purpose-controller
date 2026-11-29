#pragma once

// Board definition: 30-pin ESP32-WROOM-32 development board (DECISIONS.md D-003, P-001).
// Platform-independent C++20, no ESP-IDF headers, no hardware access. `gpio` and `adc1_channel`
// hold the native ESP-IDF numbers (gpio_num_t / adc_channel_t enumerator values); the target
// build checks the table against the SoC headers in board_sdk_check.cpp.
// Printed labels were confirmed against the physical board in M0.8 (user-reported visual inspection).

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace board {

enum class Function : uint8_t { DigitalInput, DigitalOutput, Pwm, Adc };
enum class Pull : uint8_t { None, Up, Down };

enum class Status : uint8_t {
    Ok,
    UnknownLabel,
    NotConfigurable,  // power, ground or EN header position
    ConsoleReserved,  // UART0 console pin
    BootStrapReserved,  // boot-strapping pin (D2, D5, D12, D15): reserved for every function (DECISIONS.md C-042)
    InputOnly,        // cannot be an output or PWM
    NoAdc1,           // no ADC1 channel (and not an ADC2 pin)
    Adc2Unsupported,  // ADC2 pin: rejected in v1 (PLAN §2.1)
    NoInternalPull,   // pull-up/pull-down requested on a pin without internal pulls
};

struct Pin {
    std::string_view label;
    int8_t gpio = -1;
    int8_t adc1_channel = -1;
    bool adc2 = false;
    bool input_only = false;
    bool no_internal_pull = false;
    bool boot_strap = false;
    bool console = false;
};

inline constexpr int kGpioMax = 39;
inline constexpr int kAdc1ChannelCount = 8;

// GPIO header pins, in PLAN §2.1 header order: left column top to bottom, then right column.
inline constexpr Pin kPins[] = {
    {.label = "D15", .gpio = 15, .adc2 = true, .boot_strap = true},
    {.label = "D2", .gpio = 2, .adc2 = true, .boot_strap = true},
    {.label = "D4", .gpio = 4, .adc2 = true},
    {.label = "RX2", .gpio = 16},
    {.label = "TX2", .gpio = 17},
    {.label = "D5", .gpio = 5, .boot_strap = true},
    {.label = "D18", .gpio = 18},
    {.label = "D19", .gpio = 19},
    {.label = "D21", .gpio = 21},
    {.label = "RX0", .gpio = 3, .console = true},
    {.label = "TX0", .gpio = 1, .console = true},
    {.label = "D22", .gpio = 22},
    {.label = "D23", .gpio = 23},
    {.label = "D13", .gpio = 13, .adc2 = true},
    {.label = "D12", .gpio = 12, .adc2 = true, .boot_strap = true},
    {.label = "D14", .gpio = 14, .adc2 = true},
    {.label = "D27", .gpio = 27, .adc2 = true},
    {.label = "D26", .gpio = 26, .adc2 = true},
    {.label = "D25", .gpio = 25, .adc2 = true},
    {.label = "D33", .gpio = 33, .adc1_channel = 5},
    {.label = "D32", .gpio = 32, .adc1_channel = 4},
    {.label = "D35", .gpio = 35, .adc1_channel = 7, .input_only = true, .no_internal_pull = true},
    {.label = "D34", .gpio = 34, .adc1_channel = 6, .input_only = true, .no_internal_pull = true},
    {.label = "VN", .gpio = 39, .adc1_channel = 3, .input_only = true, .no_internal_pull = true},
    {.label = "VP", .gpio = 36, .adc1_channel = 0, .input_only = true, .no_internal_pull = true},
};

// Header positions that are not GPIOs (the board has two GND pins).
inline constexpr std::string_view kNonConfigurable[] = {"3V3", "VIN", "GND", "EN"};

struct Lookup {
    Status status;
    const Pin* pin;  // non-null only when status == Ok
};

// Exact, case-sensitive match of the label used in configuration.
constexpr Lookup lookup(std::string_view label)
{
    for (const Pin& pin : kPins) {
        if (pin.label == label) {
            return {Status::Ok, &pin};
        }
    }
    for (const std::string_view fixed : kNonConfigurable) {
        if (fixed == label) {
            return {Status::NotConfigurable, nullptr};
        }
    }
    return {Status::UnknownLabel, nullptr};
}

constexpr Status check_function(const Pin& pin, Function function)
{
    if (pin.console) {
        return Status::ConsoleReserved;
    }
    if (pin.boot_strap) {
        return Status::BootStrapReserved;
    }
    switch (function) {
    case Function::DigitalInput:
        return Status::Ok;
    case Function::DigitalOutput:
    case Function::Pwm:
        return pin.input_only ? Status::InputOnly : Status::Ok;
    case Function::Adc:
        if (pin.adc2) {
            return Status::Adc2Unsupported;
        }
        return pin.adc1_channel >= 0 ? Status::Ok : Status::NoAdc1;
    }
    return Status::NotConfigurable;  // invalid enumerator value
}

constexpr Status check_pull(const Pin& pin, Pull pull)
{
    return (pull != Pull::None && pin.no_internal_pull) ? Status::NoInternalPull : Status::Ok;
}

enum class TableError : uint8_t {
    Ok,
    EmptyLabel,
    DuplicateLabel,
    GpioOutOfRange,
    DuplicateGpio,
    Adc1ChannelOutOfRange,
    DuplicateAdc1Channel,
    Adc1AndAdc2,
};

// Consistency check of a board table; used on kPins/kNonConfigurable and on deliberately bad tables in tests.
constexpr TableError check_table(std::span<const Pin> pins, std::span<const std::string_view> fixed)
{
    for (std::size_t i = 0; i < pins.size(); ++i) {
        const Pin& a = pins[i];
        if (a.label.empty()) {
            return TableError::EmptyLabel;
        }
        if (a.gpio < 0 || a.gpio > kGpioMax) {
            return TableError::GpioOutOfRange;
        }
        if (a.adc1_channel < -1 || a.adc1_channel >= kAdc1ChannelCount) {
            return TableError::Adc1ChannelOutOfRange;
        }
        if (a.adc1_channel >= 0 && a.adc2) {
            return TableError::Adc1AndAdc2;
        }
        for (std::size_t j = i + 1; j < pins.size(); ++j) {
            const Pin& b = pins[j];
            if (a.label == b.label) {
                return TableError::DuplicateLabel;
            }
            if (a.gpio == b.gpio) {
                return TableError::DuplicateGpio;
            }
            if (a.adc1_channel >= 0 && a.adc1_channel == b.adc1_channel) {
                return TableError::DuplicateAdc1Channel;
            }
        }
        for (const std::string_view f : fixed) {
            if (a.label == f) {
                return TableError::DuplicateLabel;
            }
        }
    }
    for (std::size_t i = 0; i < fixed.size(); ++i) {
        if (fixed[i].empty()) {
            return TableError::EmptyLabel;
        }
        for (std::size_t j = i + 1; j < fixed.size(); ++j) {
            if (fixed[i] == fixed[j]) {
                return TableError::DuplicateLabel;
            }
        }
    }
    return TableError::Ok;
}

}  // namespace board

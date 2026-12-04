#pragma once

#include <cstdint>

namespace bench {

struct Case {
    char key;
    const char *description;
    const char *json;
    const char *input;
    const char *pwm;
    uint32_t update;
    uint32_t invalid;
    bool adc = false;
};

inline constexpr Case kCases[] = {
    {'a', "D18 input", R"({"version":1,"scan_interval_ms":10,"pins":{"D18":{"function":"digital_input","name":"in","debounce_scans":1,"pull":"none"}}})", "D18", nullptr, 0, 0},
    {'b', "D4 input", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"digital_input","name":"in","debounce_scans":1,"pull":"none"}}})", "D4", nullptr, 0, 0},
    {'c', "D19 output 0", R"({"version":1,"scan_interval_ms":10,"pins":{"D19":{"function":"digital_output","name":"out","initial_value":0}}})", nullptr, nullptr, 0, 0},
    {'d', "D19 output 1", R"({"version":1,"scan_interval_ms":10,"pins":{"D19":{"function":"digital_output","name":"out","initial_value":1}}})", nullptr, nullptr, 0, 0},
    {'e', "D4 output 0", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"digital_output","name":"out","initial_value":0}}})", nullptr, nullptr, 0, 0},
    {'f', "D4 output 1", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"digital_output","name":"out","initial_value":1}}})", nullptr, nullptr, 0, 0},
    {'g', "D25/D26 PWM default", R"({"version":1,"scan_interval_ms":10,"pins":{"D25":{"function":"pwm","name":"p0","initial_value":256},"D26":{"function":"pwm","name":"p1","initial_value":512}}})", nullptr, "D25", 768, 1024},
    {'h', "D25/D26 PWM 2kHz/12bit", R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":2000,"resolution_bits":12},"pins":{"D25":{"function":"pwm","name":"p0","initial_value":1024},"D26":{"function":"pwm","name":"p1","initial_value":2048}}})", nullptr, "D25", 3072, 4096},
    {'i', "D4 PWM default", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"pwm","name":"p4","initial_value":512}}})", nullptr, nullptr, 0, 0},
    {'j', "ADC D32/D33/D34", R"({"version":1,"scan_interval_ms":10,"pins":{"D32":{"function":"adc","name":"a32","median_length":1,"average_length":1,"attenuation":"0db"},"D33":{"function":"adc","name":"a33","median_length":1,"average_length":1,"attenuation":"6db"},"D34":{"function":"adc","name":"a34","median_length":1,"average_length":1,"attenuation":"12db"}}})", nullptr, nullptr, 0, 0, true},
    {'l', "D19/D23 divider to D34", R"({"version":1,"scan_interval_ms":10,"pins":{"D19":{"function":"digital_output","name":"high","initial_value":1},"D23":{"function":"digital_output","name":"low","initial_value":0},"D34":{"function":"adc","name":"adc","median_length":1,"average_length":1,"attenuation":"12db"}}})", nullptr, nullptr, 0, 0, true},
};

inline const Case *find_case(char key)
{
    for (const auto &item : kCases) if (item.key == key) return &item;
    return nullptr;
}

}  // namespace bench

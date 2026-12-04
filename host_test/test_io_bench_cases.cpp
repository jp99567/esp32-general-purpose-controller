#include "unity.h"
#include "app_config.hpp"
#include "cases.hpp"

namespace {
struct Expected {
    char key;
    const char *pin;
    board::Function function;
    uint32_t initial;
    const char *second_pin;
    uint32_t second_initial;
    uint32_t frequency;
    uint8_t bits;
};
constexpr Expected expected[] = {
    {'a', "D18", board::Function::DigitalInput, 0, nullptr, 0, 1000, 10},
    {'b', "D4", board::Function::DigitalInput, 0, nullptr, 0, 1000, 10},
    {'c', "D19", board::Function::DigitalOutput, 0, nullptr, 0, 1000, 10},
    {'d', "D19", board::Function::DigitalOutput, 1, nullptr, 0, 1000, 10},
    {'e', "D4", board::Function::DigitalOutput, 0, nullptr, 0, 1000, 10},
    {'f', "D4", board::Function::DigitalOutput, 1, nullptr, 0, 1000, 10},
    {'g', "D25", board::Function::Pwm, 256, "D26", 512, 1000, 10},
    {'h', "D25", board::Function::Pwm, 1024, "D26", 2048, 2000, 12},
    {'i', "D4", board::Function::Pwm, 512, nullptr, 0, 1000, 10},
};
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
}

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_cases_are_valid_and_isolated(void)
{
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected) / sizeof(expected[0]) + 2, sizeof(bench::kCases) / sizeof(bench::kCases[0]));
    TEST_ASSERT_NULL(bench::find_case('?'));
    for (const auto &want : expected) {
        const auto *item = bench::find_case(want.key);
        TEST_ASSERT_NOT_NULL(item);
        const auto parsed = app_config::parse(item->json);
        TEST_ASSERT_TRUE_MESSAGE(parsed.ok, parsed.error.c_str());
        TEST_ASSERT_EQUAL_UINT32(want.frequency, parsed.config.pwm.frequency_hz);
        TEST_ASSERT_EQUAL_UINT8(want.bits, parsed.config.pwm.resolution_bits);
        std::size_t count = 0;
        for (const auto &pin : parsed.config.pins) if (pin.used) ++count;
        TEST_ASSERT_EQUAL_UINT32(want.second_pin ? 2 : 1, count);
        const auto &pin = parsed.config.pins[index(want.pin)];
        TEST_ASSERT_TRUE(pin.used);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(want.function), static_cast<int>(pin.function));
        TEST_ASSERT_EQUAL_UINT32(want.initial, pin.initial_value);
        if (want.function == board::Function::DigitalInput) {
            TEST_ASSERT_NOT_NULL(item->input);
            TEST_ASSERT_EQUAL_STRING(want.pin, item->input);
            TEST_ASSERT_EQUAL_INT(static_cast<int>(board::Pull::None), static_cast<int>(pin.pull));
            TEST_ASSERT_EQUAL_UINT32(1, pin.debounce_scans);
        } else {
            TEST_ASSERT_NULL(item->input);
        }
        if (want.second_pin) {
            const auto &second = parsed.config.pins[index(want.second_pin)];
            TEST_ASSERT_TRUE(second.used);
            TEST_ASSERT_EQUAL_INT(static_cast<int>(board::Function::Pwm), static_cast<int>(second.function));
            TEST_ASSERT_EQUAL_UINT32(want.second_initial, second.initial_value);
            TEST_ASSERT_EQUAL_STRING(want.pin, item->pwm);
            TEST_ASSERT_EQUAL_UINT32(3U << (want.bits - 2), item->update);
            TEST_ASSERT_EQUAL_UINT32(1U << want.bits, item->invalid);
        } else {
            TEST_ASSERT_NULL(item->pwm);
        }
    }
    const auto *adc_case = bench::find_case('j');
    TEST_ASSERT_NOT_NULL(adc_case);
    TEST_ASSERT_TRUE(adc_case->adc);
    const auto parsed = app_config::parse(adc_case->json);
    TEST_ASSERT_TRUE_MESSAGE(parsed.ok, parsed.error.c_str());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(app_config::AdcAttenuation::Db0), static_cast<int>(parsed.config.pins[index("D32")].attenuation));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(app_config::AdcAttenuation::Db6), static_cast<int>(parsed.config.pins[index("D33")].attenuation));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(app_config::AdcAttenuation::Db12), static_cast<int>(parsed.config.pins[index("D34")].attenuation));
    const auto divider = app_config::parse(bench::find_case('l')->json);
    TEST_ASSERT_TRUE_MESSAGE(divider.ok, divider.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, divider.config.pins[index("D19")].initial_value);
    TEST_ASSERT_EQUAL_UINT32(0, divider.config.pins[index("D23")].initial_value);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(board::Function::Adc), static_cast<int>(divider.config.pins[index("D34")].function));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_cases_are_valid_and_isolated);
    return UNITY_END();
}

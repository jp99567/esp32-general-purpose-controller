#include "unity.h"

#include "board.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

using board::Function;
using board::Pin;
using board::Pull;
using board::Status;
using board::TableError;

namespace {

// Expected data, written independently of board.hpp: labels and header order from PLAN §2.1,
// GPIO numbers from the printed "(n)" hints and common ESP32 naming, ADC channels from
// soc/adc_channel.h, flags from docs gpio/esp32.inc, the ESP32 datasheet v5.3 (strapping pins)
// and soc/uart_pins.h. These tests do not read the board; the printed labels were confirmed by the user in M0.8.
struct Expect {
    const char *label;
    int gpio;
    int adc1;
    bool adc2;
    bool input_only;
    bool strap;
    bool console;
};

const Expect kExpected[] = {
    // label gpio adc1 adc2   in_only strap console
    {"D15", 15, -1, true, false, true, false},
    {"D2", 2, -1, true, false, true, false},
    {"D4", 4, -1, true, false, false, false},
    {"RX2", 16, -1, false, false, false, false},
    {"TX2", 17, -1, false, false, false, false},
    {"D5", 5, -1, false, false, true, false},
    {"D18", 18, -1, false, false, false, false},
    {"D19", 19, -1, false, false, false, false},
    {"D21", 21, -1, false, false, false, false},
    {"RX0", 3, -1, false, false, false, true},
    {"TX0", 1, -1, false, false, false, true},
    {"D22", 22, -1, false, false, false, false},
    {"D23", 23, -1, false, false, false, false},
    {"D13", 13, -1, true, false, false, false},
    {"D12", 12, -1, true, false, true, false},
    {"D14", 14, -1, true, false, false, false},
    {"D27", 27, -1, true, false, false, false},
    {"D26", 26, -1, true, false, false, false},
    {"D25", 25, -1, true, false, false, false},
    {"D33", 33, 5, false, false, false, false},
    {"D32", 32, 4, false, false, false, false},
    {"D35", 35, 7, false, true, false, false},
    {"D34", 34, 6, false, true, false, false},
    {"VN", 39, 3, false, true, false, false},
    {"VP", 36, 0, false, true, false, false},
};
constexpr std::size_t kExpectedCount = sizeof(kExpected) / sizeof(kExpected[0]);

// PLAN §2.1 header layout, USB at top, top to bottom; nullptr gpio entries are non-GPIO positions.
struct Position {
    const char *left;
    const char *right;
};
const Position kLayout[] = {
    {"3V3", "VIN"}, {"GND", "GND"}, {"D15", "D13"}, {"D2", "D12"}, {"D4", "D14"},
    {"RX2", "D27"}, {"TX2", "D26"}, {"D5", "D25"},  {"D18", "D33"}, {"D19", "D32"},
    {"D21", "D35"}, {"RX0", "D34"}, {"TX0", "VN"},  {"D22", "VP"},  {"D23", "EN"},
};

void expect_status(Status expected, Status actual, const char *label)
{
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(expected), static_cast<int>(actual), label);
}

const Pin &pin_of(const char *label)
{
    const board::Lookup found = board::lookup(label);
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(Status::Ok), static_cast<int>(found.status), label);
    TEST_ASSERT_NOT_NULL_MESSAGE(found.pin, label);
    return *found.pin;
}

constexpr std::span<const std::string_view> kNoFixed{};

}  // namespace

static void test_table_sizes_match_candidate_layout(void)
{
    TEST_ASSERT_EQUAL_UINT32(25u, kExpectedCount);
    TEST_ASSERT_EQUAL_UINT32(kExpectedCount, sizeof(board::kPins) / sizeof(board::kPins[0]));
    TEST_ASSERT_EQUAL_UINT32(4u, sizeof(board::kNonConfigurable) / sizeof(board::kNonConfigurable[0]));
    TEST_ASSERT_EQUAL_UINT32(15u, sizeof(kLayout) / sizeof(kLayout[0]));
}

static void test_every_supported_label_resolves_to_native_gpio(void)
{
    for (const Expect &e : kExpected) {
        const Pin &pin = pin_of(e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.gpio, pin.gpio, e.label);
        TEST_ASSERT_TRUE_MESSAGE(pin.label == e.label, e.label);
    }
}

static void test_flags_match_expected_data(void)
{
    for (const Expect &e : kExpected) {
        const Pin &pin = pin_of(e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.adc1, pin.adc1_channel, e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.adc2, pin.adc2, e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.input_only, pin.input_only, e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.input_only, pin.no_internal_pull, e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.strap, pin.boot_strap, e.label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(e.console, pin.console, e.label);
    }
}

static void test_header_layout_every_position_resolves(void)
{
    for (const Position &row : kLayout) {
        for (const char *label : {row.left, row.right}) {
            const board::Lookup found = board::lookup(label);
            const bool is_gpio = found.status == Status::Ok;
            const bool is_fixed = found.status == Status::NotConfigurable;
            TEST_ASSERT_TRUE_MESSAGE(is_gpio || is_fixed, label);
            TEST_ASSERT_EQUAL_INT_MESSAGE(is_gpio, found.pin != nullptr, label);
        }
    }
}

static void test_header_layout_covers_all_table_entries_once(void)
{
    // Each GPIO entry appears exactly once in the 30 header positions; the two GND positions are the only repeat.
    for (const Pin &pin : board::kPins) {
        int seen = 0;
        for (const Position &row : kLayout) {
            seen += (pin.label == row.left) + (pin.label == row.right);
        }
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, seen, std::string(pin.label).c_str());
    }
}

static void test_unknown_and_invalid_labels_rejected(void)
{
    const char *bad[] = {"",        "d34",     "D34 ",   " D34",   "D 34",    "GPIO34", "34",   "D0",    "D1",
                         "D3",      "D6",      "D7",     "D8",     "D9",      "D10",    "D11",  "D16",   "D17",
                         "D20",     "D24",     "D28",    "D36",    "D39",     "D40",    "D100", "RX2 (16)", "TX0 (1)",
                         "VP (36)", "SVP",     "SVN",    "vp",     "Vn",      "rx0",    "3v3",  "gnd",   "en",
                         "TX1",     "RX1",     "D34\n",  "D-1",    "D+1",     "D#",     "D/2",  "VP/VN", "0"};
    for (const char *label : bad) {
        const board::Lookup found = board::lookup(label);
        expect_status(Status::UnknownLabel, found.status, label);
        TEST_ASSERT_NULL_MESSAGE(found.pin, label);
    }
}

static void test_label_with_embedded_nul_rejected(void)
{
    const board::Lookup found = board::lookup(std::string_view("D34\0", 4));
    expect_status(Status::UnknownLabel, found.status, "D34 + NUL");
    TEST_ASSERT_NULL(found.pin);
}

static void test_power_ground_and_en_are_not_configurable(void)
{
    for (const char *label : {"3V3", "VIN", "GND", "EN"}) {
        const board::Lookup found = board::lookup(label);
        expect_status(Status::NotConfigurable, found.status, label);
        TEST_ASSERT_NULL_MESSAGE(found.pin, label);
    }
}

static void test_adc1_channel_mapping(void)
{
    TEST_ASSERT_EQUAL_INT(0, pin_of("VP").adc1_channel);   // GPIO36
    TEST_ASSERT_EQUAL_INT(3, pin_of("VN").adc1_channel);   // GPIO39
    TEST_ASSERT_EQUAL_INT(4, pin_of("D32").adc1_channel);
    TEST_ASSERT_EQUAL_INT(5, pin_of("D33").adc1_channel);
    TEST_ASSERT_EQUAL_INT(6, pin_of("D34").adc1_channel);
    TEST_ASSERT_EQUAL_INT(7, pin_of("D35").adc1_channel);
    for (const char *label : {"VP", "VN", "D32", "D33", "D34", "D35"}) {
        expect_status(Status::Ok, board::check_function(pin_of(label), Function::Adc), label);
    }
}

static void test_adc2_pins_rejected_for_adc(void)
{
    // D2, D12 and D15 are also ADC2 pins but are boot-strap reserved first (see the boot-strap tests).
    for (const char *label : {"D4", "D13", "D14", "D27", "D26", "D25"}) {
        expect_status(Status::Adc2Unsupported, board::check_function(pin_of(label), Function::Adc), label);
    }
}

static void test_pins_without_any_adc_rejected_for_adc(void)
{
    for (const char *label : {"RX2", "TX2", "D18", "D19", "D21", "D22", "D23"}) {
        expect_status(Status::NoAdc1, board::check_function(pin_of(label), Function::Adc), label);
    }
}

static void test_input_only_pins_reject_output_and_pwm(void)
{
    for (const char *label : {"D34", "D35", "VP", "VN"}) {
        const Pin &pin = pin_of(label);
        expect_status(Status::Ok, board::check_function(pin, Function::DigitalInput), label);
        expect_status(Status::InputOnly, board::check_function(pin, Function::DigitalOutput), label);
        expect_status(Status::InputOnly, board::check_function(pin, Function::Pwm), label);
    }
}

static void test_output_capable_pins_accept_all_digital_functions(void)
{
    for (const Expect &e : kExpected) {
        if (e.input_only || e.console || e.strap) {
            continue;
        }
        const Pin &pin = pin_of(e.label);
        expect_status(Status::Ok, board::check_function(pin, Function::DigitalInput), e.label);
        expect_status(Status::Ok, board::check_function(pin, Function::DigitalOutput), e.label);
        expect_status(Status::Ok, board::check_function(pin, Function::Pwm), e.label);
    }
}

static void test_input_only_pins_reject_internal_pulls(void)
{
    for (const char *label : {"D34", "D35", "VP", "VN"}) {
        const Pin &pin = pin_of(label);
        expect_status(Status::Ok, board::check_pull(pin, Pull::None), label);
        expect_status(Status::NoInternalPull, board::check_pull(pin, Pull::Up), label);
        expect_status(Status::NoInternalPull, board::check_pull(pin, Pull::Down), label);
    }
}

static void test_other_pins_accept_every_pull(void)
{
    for (const Expect &e : kExpected) {
        if (e.input_only) {
            continue;
        }
        const Pin &pin = pin_of(e.label);
        expect_status(Status::Ok, board::check_pull(pin, Pull::None), e.label);
        expect_status(Status::Ok, board::check_pull(pin, Pull::Up), e.label);
        expect_status(Status::Ok, board::check_pull(pin, Pull::Down), e.label);
    }
}

static void test_uart0_pins_are_reserved_for_every_function(void)
{
    TEST_ASSERT_EQUAL_INT(3, pin_of("RX0").gpio);
    TEST_ASSERT_EQUAL_INT(1, pin_of("TX0").gpio);
    for (const char *label : {"RX0", "TX0"}) {
        const Pin &pin = pin_of(label);
        TEST_ASSERT_TRUE_MESSAGE(pin.console, label);
        for (const Function f : {Function::DigitalInput, Function::DigitalOutput, Function::Pwm, Function::Adc}) {
            expect_status(Status::ConsoleReserved, board::check_function(pin, f), label);
        }
    }
    int console_pins = 0;
    for (const Pin &pin : board::kPins) {
        console_pins += pin.console;
    }
    TEST_ASSERT_EQUAL_INT(2, console_pins);
}

static void test_uart2_pins_are_ordinary_gpio(void)
{
    TEST_ASSERT_EQUAL_INT(16, pin_of("RX2").gpio);
    TEST_ASSERT_EQUAL_INT(17, pin_of("TX2").gpio);
    expect_status(Status::Ok, board::check_function(pin_of("RX2"), Function::DigitalOutput), "RX2");
    expect_status(Status::Ok, board::check_function(pin_of("TX2"), Function::Pwm), "TX2");
}

static void test_boot_strap_flags_are_exactly_d2_d5_d12_d15(void)
{
    // GPIO0 is a strapping pin but is not on the listed headers; GPIO4 is not a strapping pin (C-042).
    bool strap[40] = {};
    for (const Pin &pin : board::kPins) {
        strap[pin.gpio] = pin.boot_strap;
    }
    for (int gpio = 0; gpio < 40; ++gpio) {
        const bool expected = (gpio == 2 || gpio == 5 || gpio == 12 || gpio == 15);
        TEST_ASSERT_EQUAL_INT_MESSAGE(expected, strap[gpio], "boot-strap flag");
    }
}

static void test_boot_strap_pins_are_reserved_for_every_function(void)
{
    // Exact label lookup still finds the pin, so the validator can name it in its error (C-042).
    const int expected_gpio[] = {2, 5, 12, 15};
    int i = 0;
    for (const char *label : {"D2", "D5", "D12", "D15"}) {
        const board::Lookup found = board::lookup(label);
        expect_status(Status::Ok, found.status, label);
        TEST_ASSERT_NOT_NULL_MESSAGE(found.pin, label);
        TEST_ASSERT_EQUAL_INT_MESSAGE(expected_gpio[i++], found.pin->gpio, label);
        // Reserved takes precedence over every other reason, including ADC2 and "no ADC".
        for (const Function f : {Function::DigitalInput, Function::DigitalOutput, Function::Pwm, Function::Adc}) {
            expect_status(Status::BootStrapReserved, board::check_function(*found.pin, f), label);
        }
    }
}

static void test_boot_strap_rejection_is_distinct_from_the_other_rejections(void)
{
    const Status reserved = Status::BootStrapReserved;
    for (const Status other : {Status::Ok, Status::UnknownLabel, Status::NotConfigurable, Status::ConsoleReserved,
                               Status::InputOnly, Status::NoAdc1, Status::Adc2Unsupported, Status::NoInternalPull}) {
        TEST_ASSERT_NOT_EQUAL(static_cast<int>(other), static_cast<int>(reserved));
    }
    // The console reservation is reported as such, not as a boot-strap pin.
    expect_status(Status::ConsoleReserved, board::check_function(pin_of("RX0"), Function::DigitalInput), "RX0");
    expect_status(Status::ConsoleReserved, board::check_function(pin_of("TX0"), Function::Pwm), "TX0");
}

static void test_d4_is_allowed_for_digital_and_pwm_but_not_adc(void)
{
    const Pin &d4 = pin_of("D4");
    TEST_ASSERT_EQUAL_INT(4, d4.gpio);
    TEST_ASSERT_FALSE(d4.boot_strap);
    TEST_ASSERT_FALSE(d4.console);
    expect_status(Status::Ok, board::check_function(d4, Function::DigitalInput), "D4 input");
    expect_status(Status::Ok, board::check_function(d4, Function::DigitalOutput), "D4 output");
    expect_status(Status::Ok, board::check_function(d4, Function::Pwm), "D4 pwm");
    expect_status(Status::Adc2Unsupported, board::check_function(d4, Function::Adc), "D4 adc");
    for (const Pull pull : {Pull::None, Pull::Up, Pull::Down}) {
        expect_status(Status::Ok, board::check_pull(d4, pull), "D4 pull");
    }
}

static void test_exactly_19_header_pins_accept_at_least_one_function(void)
{
    // 25 GPIO header pins - 2 console (RX0, TX0) - 4 boot-strap (D2, D5, D12, D15) = 19 (C-041).
    const char *eligible[] = {"D4",  "RX2", "TX2", "D18", "D19", "D21", "D22", "D23", "D13", "D14",
                              "D27", "D26", "D25", "D33", "D32", "D35", "D34", "VN",  "VP"};
    const char *excluded[] = {"RX0", "TX0", "D2", "D5", "D12", "D15"};
    TEST_ASSERT_EQUAL_UINT32(19u, sizeof(eligible) / sizeof(eligible[0]));

    int count = 0;
    for (const Pin &pin : board::kPins) {
        bool any = false;
        for (const Function f : {Function::DigitalInput, Function::DigitalOutput, Function::Pwm, Function::Adc}) {
            any = any || board::check_function(pin, f) == Status::Ok;
        }
        count += any;
    }
    TEST_ASSERT_EQUAL_INT(19, count);

    for (const char *label : eligible) {
        const Pin &pin = pin_of(label);
        bool any = false;
        for (const Function f : {Function::DigitalInput, Function::DigitalOutput, Function::Pwm, Function::Adc}) {
            any = any || board::check_function(pin, f) == Status::Ok;
        }
        TEST_ASSERT_TRUE_MESSAGE(any, label);
    }
    for (const char *label : excluded) {
        const Pin &pin = pin_of(label);
        for (const Function f : {Function::DigitalInput, Function::DigitalOutput, Function::Pwm, Function::Adc}) {
            TEST_ASSERT_TRUE_MESSAGE(board::check_function(pin, f) != Status::Ok, label);
        }
    }
}

static void test_gpio0_is_not_exposed(void)
{
    for (const Pin &pin : board::kPins) {
        TEST_ASSERT_NOT_EQUAL(0, pin.gpio);
    }
}

static void test_board_table_is_consistent(void)
{
    TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Ok),
                          static_cast<int>(board::check_table(board::kPins, board::kNonConfigurable)));
}

static TableError check(std::span<const Pin> pins, std::span<const std::string_view> fixed = kNoFixed)
{
    return board::check_table(pins, fixed);
}

static void test_table_check_detects_duplicate_and_inconsistent_entries(void)
{
    {
        const Pin t[] = {{.label = "A", .gpio = 1}, {.label = "B", .gpio = 2}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Ok), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1}, {.label = "A", .gpio = 2}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::DuplicateLabel), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1}, {.label = "B", .gpio = 1}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::DuplicateGpio), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1, .adc1_channel = 3}, {.label = "B", .gpio = 2, .adc1_channel = 3}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::DuplicateAdc1Channel), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "", .gpio = 1}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::EmptyLabel), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A"}};  // gpio left at -1
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::GpioOutOfRange), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = board::kGpioMax + 1}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::GpioOutOfRange), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1, .adc1_channel = board::kAdc1ChannelCount}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Adc1ChannelOutOfRange), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1, .adc1_channel = -2}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Adc1ChannelOutOfRange), static_cast<int>(check(t)));
    }
    {
        const Pin t[] = {{.label = "A", .gpio = 1, .adc1_channel = 2, .adc2 = true}};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Adc1AndAdc2), static_cast<int>(check(t)));
    }
}

static void test_table_check_detects_fixed_label_problems(void)
{
    const Pin pins[] = {{.label = "A", .gpio = 1}};
    {
        const std::string_view fixed[] = {"A"};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::DuplicateLabel), static_cast<int>(check(pins, fixed)));
    }
    {
        const std::string_view fixed[] = {"GND", "GND"};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::DuplicateLabel), static_cast<int>(check(pins, fixed)));
    }
    {
        const std::string_view fixed[] = {""};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::EmptyLabel), static_cast<int>(check(pins, fixed)));
    }
    {
        const std::string_view fixed[] = {"3V3", "GND"};
        TEST_ASSERT_EQUAL_INT(static_cast<int>(TableError::Ok), static_cast<int>(check(pins, fixed)));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_table_sizes_match_candidate_layout);
    RUN_TEST(test_every_supported_label_resolves_to_native_gpio);
    RUN_TEST(test_flags_match_expected_data);
    RUN_TEST(test_header_layout_every_position_resolves);
    RUN_TEST(test_header_layout_covers_all_table_entries_once);
    RUN_TEST(test_unknown_and_invalid_labels_rejected);
    RUN_TEST(test_label_with_embedded_nul_rejected);
    RUN_TEST(test_power_ground_and_en_are_not_configurable);
    RUN_TEST(test_adc1_channel_mapping);
    RUN_TEST(test_adc2_pins_rejected_for_adc);
    RUN_TEST(test_pins_without_any_adc_rejected_for_adc);
    RUN_TEST(test_input_only_pins_reject_output_and_pwm);
    RUN_TEST(test_output_capable_pins_accept_all_digital_functions);
    RUN_TEST(test_input_only_pins_reject_internal_pulls);
    RUN_TEST(test_other_pins_accept_every_pull);
    RUN_TEST(test_uart0_pins_are_reserved_for_every_function);
    RUN_TEST(test_uart2_pins_are_ordinary_gpio);
    RUN_TEST(test_boot_strap_flags_are_exactly_d2_d5_d12_d15);
    RUN_TEST(test_boot_strap_pins_are_reserved_for_every_function);
    RUN_TEST(test_boot_strap_rejection_is_distinct_from_the_other_rejections);
    RUN_TEST(test_d4_is_allowed_for_digital_and_pwm_but_not_adc);
    RUN_TEST(test_exactly_19_header_pins_accept_at_least_one_function);
    RUN_TEST(test_gpio0_is_not_exposed);
    RUN_TEST(test_board_table_is_consistent);
    RUN_TEST(test_table_check_detects_duplicate_and_inconsistent_entries);
    RUN_TEST(test_table_check_detects_fixed_label_problems);
    return UNITY_END();
}

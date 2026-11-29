#include "unity.h"

#include "app_config.hpp"

#include <cstdint>
#include <string>
#include <vector>

using app_config::PwmPairStatus;
using app_config::check_pwm_pair;
using app_config::parse;
using app_config::plan_pwm;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static_assert(app_config::kMaxPwmChannels == 8 && app_config::kMaxPwmTimers == 4);
static_assert(check_pwm_pair(1000, 10) == PwmPairStatus::Ok);  // the default
static_assert(check_pwm_pair(20000000, 3) == PwmPairStatus::TooFast);
static_assert(check_pwm_pair(1000, 1) == PwmPairStatus::TooSlow);

namespace {

struct Pwm {
    const char *label;
    std::string frequency;
    std::string bits;
};

std::string pwm_json(const std::vector<Pwm> &pins)
{
    std::string out = R"({"version":1,"scan_interval_ms":10,"pins":{)";
    int n = 0;
    for (const Pwm &p : pins) {
        out += (n == 0 ? "" : ",");
        out += std::string("\"") + p.label + "\":{\"function\":\"pwm\",\"name\":\"p" + std::to_string(n++) + "\",\"frequency_hz\":" + p.frequency +
               ",\"resolution_bits\":" + p.bits + "}";
    }
    return out + "}}";
}

void expect_error(const std::string &json, const char *contains)
{
    const app_config::ParseResult r = parse(json);
    TEST_ASSERT_FALSE_MESSAGE(r.ok, json.substr(0, 160).c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.normalized.empty(), "no normalized text on error");
    TEST_ASSERT_TRUE_MESSAGE(r.error.find(contains) != std::string::npos, (std::string("error '") + r.error + "' should contain '" + contains + "'").c_str());
}

const app_config::ParseResult expect_ok(const std::string &json)
{
    const app_config::ParseResult r = parse(json);
    TEST_ASSERT_TRUE_MESSAGE(r.ok, r.error.c_str());
    return r;
}

// PWM-capable pins in board-table order (output-capable, not console, not boot-strap, not input-only): D4 is first.
const char *kTableOrder[] = {"D4", "RX2", "TX2", "D18", "D19", "D21", "D22", "D23", "D13", "D14", "D27", "D26", "D25", "D33", "D32"};

std::size_t index_of(const char *label)
{
    for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
        if (board::kPins[i].label == label) {
            return i;
        }
    }
    return app_config::kPinCount;
}

}  // namespace

static void test_pair_boundaries_for_every_resolution_match_the_independent_table(void)
{
    // Lowest and highest achievable frequency per resolution, computed independently with the driver's divider formula
    // (divider = ((80e6 << 8) + f*2^bits/2) / (f*2^bits) in 256..0x3FFFF).
    struct Row {
        uint8_t bits;
        uint32_t lowest, highest;
    };
    const Row rows[] = {{1, 39063, 40000000}, {2, 19532, 20039138}, {3, 9766, 10019569}, {7, 611, 626223}, {8, 306, 313111},
                        {10, 77, 78277},      {12, 20, 19569},      {16, 2, 1223},       {20, 1, 76}};
    for (const Row &r : rows) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(PwmPairStatus::Ok), static_cast<int>(check_pwm_pair(r.lowest, r.bits)), "lowest achievable");
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(PwmPairStatus::Ok), static_cast<int>(check_pwm_pair(r.highest, r.bits)), "highest achievable");
        if (r.lowest > 1) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(PwmPairStatus::TooSlow), static_cast<int>(check_pwm_pair(r.lowest - 1, r.bits)), "just below");
        }
        if (r.highest < 40000000) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(r.highest + 1, r.bits)), "just above");
        }
    }
    // The examples of the plan: 20 MHz at 3 bits fails ("div_param=128" in the LEDC docs), 1 kHz at 10 bits is fine.
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(20000000, 3)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(40000000, 2)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooSlow), static_cast<int>(check_pwm_pair(1, 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooSlow), static_cast<int>(check_pwm_pair(1000, 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::Ok), static_cast<int>(check_pwm_pair(1000, 10)));
}

static void test_pair_rule_equals_the_counter_clock_window_over_a_wide_sweep(void)
{
    // Independent oracle: the divider depends only on f * 2^bits, and the achievable window is 78,126 .. 80,156,555.
    for (uint8_t bits = 1; bits <= 20; ++bits) {
        for (uint32_t f = 1; f <= 200000; f += (f < 5000 ? 1 : 37)) {
            const uint64_t counts = static_cast<uint64_t>(f) << bits;
            const bool expected = counts >= 78126 && counts <= 80156555;
            TEST_ASSERT_EQUAL_INT_MESSAGE(expected, check_pwm_pair(f, bits) == PwmPairStatus::Ok, "window rule");
        }
    }
    // Invalid inputs never divide by zero and are never reported as achievable.
    TEST_ASSERT_TRUE(check_pwm_pair(0, 10) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(1000, 0) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(1000, 21) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(0xFFFFFFFFu, 20) != PwmPairStatus::Ok);  // 64-bit product, no wrap
}

static void test_unachievable_pair_is_rejected_with_a_pin_specific_error(void)
{
    expect_error(pwm_json({{"D25", "20000000", "3"}}), "D25: frequency_hz 20000000 with resolution_bits 3 cannot be achieved by the LEDC timer: reduce");
    expect_error(pwm_json({{"D25", "1000", "1"}}), "D25: frequency_hz 1000 with resolution_bits 1 cannot be achieved by the LEDC timer: increase");
    expect_error(pwm_json({{"D4", "1", "1"}}), "D4: frequency_hz 1 with resolution_bits 1 cannot be achieved");
    expect_error(pwm_json({{"D18", "40000000", "20"}}), "D18: frequency_hz 40000000 with resolution_bits 20 cannot be achieved");
    // Achievable pairs at the boundaries are accepted.
    expect_ok(pwm_json({{"D25", "77", "10"}}));
    expect_ok(pwm_json({{"D25", "78277", "10"}}));
    expect_error(pwm_json({{"D25", "76", "10"}}), "increase");
    expect_error(pwm_json({{"D25", "78278", "10"}}), "reduce");
    // The defaults (1 kHz, 10 bits) are achievable.
    expect_ok(R"({"version":1,"scan_interval_ms":10,"pins":{"D25":{"function":"pwm","name":"p"}}})");
    // The unachievable pair is reported even when a valid pin comes first in the input.
    expect_error(pwm_json({{"D4", "1000", "10"}, {"D25", "20000000", "3"}}), "D25: frequency_hz 20000000");
}

static void test_identical_pairs_share_a_timer_and_distinct_pairs_do_not(void)
{
    // Three pins with one pair: one timer, three channels on timer 0.
    const auto three = expect_ok(pwm_json({{"D4", "1000", "10"}, {"D18", "1000", "10"}, {"D25", "1000", "10"}}));
    const app_config::PwmPlanResult p3 = plan_pwm(three.config);
    TEST_ASSERT_TRUE_MESSAGE(p3.ok, p3.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(1u, p3.plan.timer_count);
    TEST_ASSERT_EQUAL_UINT32(3u, p3.plan.channel_count);
    TEST_ASSERT_EQUAL_UINT32(1000u, p3.plan.timers[0].frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(10, p3.plan.timers[0].resolution_bits);
    for (std::size_t c = 0; c < 3; ++c) {
        TEST_ASSERT_EQUAL_UINT8(0, p3.plan.channels[c].timer);
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(c), p3.plan.channels[c].channel);
    }
    // Channels follow the board-table order (D4, D18, D25), not the order in the input.
    TEST_ASSERT_EQUAL_UINT32(index_of("D4"), p3.plan.channels[0].pin_index);
    TEST_ASSERT_EQUAL_UINT32(index_of("D18"), p3.plan.channels[1].pin_index);
    TEST_ASSERT_EQUAL_UINT32(index_of("D25"), p3.plan.channels[2].pin_index);

    // Same frequency with a different resolution, and the same resolution with a different frequency, are different pairs.
    const auto mixed = expect_ok(pwm_json({{"D4", "1000", "10"}, {"D18", "1000", "12"}, {"D19", "2000", "10"}, {"D25", "1000", "10"}}));
    const app_config::PwmPlanResult pm = plan_pwm(mixed.config);
    TEST_ASSERT_TRUE(pm.ok);
    TEST_ASSERT_EQUAL_UINT32(3u, pm.plan.timer_count);
    TEST_ASSERT_EQUAL_UINT32(4u, pm.plan.channel_count);
    TEST_ASSERT_EQUAL_UINT8(0, pm.plan.channels[0].timer);  // D4  (1000, 10) -> timer 0
    TEST_ASSERT_EQUAL_UINT8(1, pm.plan.channels[1].timer);  // D18 (1000, 12) -> timer 1
    TEST_ASSERT_EQUAL_UINT8(2, pm.plan.channels[2].timer);  // D19 (2000, 10) -> timer 2
    TEST_ASSERT_EQUAL_UINT8(0, pm.plan.channels[3].timer);  // D25 (1000, 10) -> shares timer 0

    // No PWM pins: an empty plan.
    const app_config::PwmPlanResult none = plan_pwm(app_config::empty_configuration());
    TEST_ASSERT_TRUE(none.ok);
    TEST_ASSERT_EQUAL_UINT32(0u, none.plan.channel_count);
    TEST_ASSERT_EQUAL_UINT32(0u, none.plan.timer_count);
}

static void test_eight_pwm_pins_on_four_timers_are_the_maximum_that_is_accepted(void)
{
    std::vector<Pwm> pins;
    const char *pairs[][2] = {{"1000", "10"}, {"2000", "10"}, {"3000", "10"}, {"4000", "10"}};
    for (int i = 0; i < 8; ++i) {
        pins.push_back({kTableOrder[i], pairs[i / 2][0], pairs[i / 2][1]});  // 8 channels, 4 timers, two pins per timer
    }
    const auto r = expect_ok(pwm_json(pins));
    const app_config::PwmPlanResult plan = plan_pwm(r.config);
    TEST_ASSERT_TRUE(plan.ok);
    TEST_ASSERT_EQUAL_UINT32(8u, plan.plan.channel_count);
    TEST_ASSERT_EQUAL_UINT32(4u, plan.plan.timer_count);
}

static void test_the_ninth_pwm_pin_exceeds_the_channel_limit(void)
{
    std::vector<Pwm> pins;
    for (int i = 0; i < 9; ++i) {
        pins.push_back({kTableOrder[i], "1000", "10"});  // all share one timer: only the channels run out
    }
    // The 9th pin in board-table order is D13, whatever the order of the input.
    expect_error(pwm_json(pins), "D13: PWM channel limit exceeded: at most 8 PWM pins are supported");
    std::vector<Pwm> reversed(pins.rbegin(), pins.rend());
    expect_error(pwm_json(reversed), "D13: PWM channel limit exceeded");
    pins.pop_back();
    expect_ok(pwm_json(pins));  // the first 8 are accepted
}

static void test_the_fifth_distinct_pair_exceeds_the_timer_limit(void)
{
    const std::vector<Pwm> four = {{"D4", "1000", "10"}, {"RX2", "2000", "10"}, {"TX2", "3000", "10"}, {"D18", "4000", "10"}};
    expect_ok(pwm_json(four));
    std::vector<Pwm> five = four;
    five.push_back({"D19", "5000", "10"});
    expect_error(pwm_json(five), "D19: PWM timer limit exceeded: at most 4 distinct frequency/resolution pairs are supported");
    std::vector<Pwm> reversed(five.rbegin(), five.rend());
    expect_error(pwm_json(reversed), "D19: PWM timer limit exceeded");
    // A fifth pin that reuses one of the four pairs is fine.
    std::vector<Pwm> shared = four;
    shared.push_back({"D19", "3000", "10"});
    expect_ok(pwm_json(shared));
    // The first limit hit in board-table order is reported: five distinct pairs on the first five pins, then more pins.
    std::vector<Pwm> both = five;
    for (int i = 5; i < 9; ++i) {
        both.push_back({kTableOrder[i], "1000", "10"});
    }
    expect_error(pwm_json(both), "D19: PWM timer limit exceeded");
}

static void test_plan_pwm_rejects_an_unachievable_pair_in_a_configuration_not_built_by_parse(void)
{
    app_config::Configuration c = app_config::empty_configuration();
    app_config::PinConfig &pin = c.pins[index_of("D25")];
    pin.used = true;
    pin.function = board::Function::Pwm;
    pin.frequency_hz = 20000000;
    pin.resolution_bits = 3;
    const app_config::PwmPlanResult r = plan_pwm(c);
    TEST_ASSERT_FALSE(r.ok);
    TEST_ASSERT_TRUE(r.error.find("D25: frequency_hz 20000000 with resolution_bits 3 cannot be achieved") != std::string::npos);
}

static void test_gpio_and_adc_rules_are_still_the_board_rules(void)
{
    // Only six pins can be ADC pins at all (ADC1), so at most 6 ADC channels fit; the board rules, not this plan, decide that.
    int adc_capable = 0;
    for (const board::Pin &p : board::kPins) {
        adc_capable += board::check_function(p, board::Function::Adc) == board::Status::Ok;
    }
    TEST_ASSERT_EQUAL_INT(6, adc_capable);
    expect_error(pwm_json({{"D35", "1000", "10"}}), "D35 is input-only and does not support pwm");
    expect_error(pwm_json({{"D2", "1000", "10"}}), "D2 is a reserved boot-strapping pin");
    expect_error(pwm_json({{"RX0", "1000", "10"}}), "RX0 is reserved for the UART0 console");
    // The PWM-capable pins in table order are exactly the 15 listed (19 eligible minus the 4 input-only pins).
    int pwm_capable = 0;
    for (const board::Pin &p : board::kPins) {
        pwm_capable += board::check_function(p, board::Function::Pwm) == board::Status::Ok;
    }
    TEST_ASSERT_EQUAL_INT(15, pwm_capable);
    TEST_ASSERT_EQUAL_UINT32(15u, sizeof(kTableOrder) / sizeof(kTableOrder[0]));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pair_boundaries_for_every_resolution_match_the_independent_table);
    RUN_TEST(test_pair_rule_equals_the_counter_clock_window_over_a_wide_sweep);
    RUN_TEST(test_unachievable_pair_is_rejected_with_a_pin_specific_error);
    RUN_TEST(test_identical_pairs_share_a_timer_and_distinct_pairs_do_not);
    RUN_TEST(test_eight_pwm_pins_on_four_timers_are_the_maximum_that_is_accepted);
    RUN_TEST(test_the_ninth_pwm_pin_exceeds_the_channel_limit);
    RUN_TEST(test_the_fifth_distinct_pair_exceeds_the_timer_limit);
    RUN_TEST(test_plan_pwm_rejects_an_unachievable_pair_in_a_configuration_not_built_by_parse);
    RUN_TEST(test_gpio_and_adc_rules_are_still_the_board_rules);
    return UNITY_END();
}

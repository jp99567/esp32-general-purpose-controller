#include "unity.h"

#include "app_config.hpp"

#include <cstdint>
#include <string>
#include <vector>

using app_config::PwmPairStatus;
using app_config::check_pwm_pair;
using app_config::parse;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static_assert(app_config::kMaxPwmChannels == 8);
static_assert(check_pwm_pair(1000, 10) == PwmPairStatus::Ok);
static_assert(check_pwm_pair(20000000, 3) == PwmPairStatus::TooFast);
static_assert(check_pwm_pair(1000, 1) == PwmPairStatus::TooSlow);
static_assert(check_pwm_pair(40000001, 1) == PwmPairStatus::TooFast);

namespace {

constexpr const char *kPwmPins[] = {"D4", "RX2", "TX2", "D18", "D19", "D21", "D22", "D23", "D13", "D14", "D27", "D26", "D25"};

std::string pwm_doc(const std::vector<std::string> &pins, const std::string &settings = R"({"frequency_hz":1000,"resolution_bits":10})")
{
    std::string json = "{\"version\":1,\"scan_interval_ms\":10,\"pwm\":" + settings + ",\"pins\":{";
    for (std::size_t i = 0; i < pins.size(); ++i) {
        json += i == 0 ? "" : ",";
        json += pins[i];
    }
    return json + "}}";
}

std::string pwm_pin(const char *label, unsigned index, uint32_t initial = 0)
{
    return std::string("\"") + label + "\":{\"function\":\"pwm\",\"name\":\"p" + std::to_string(index) +
           "\",\"initial_value\":" + std::to_string(initial) + "}";
}

void expect_error(const std::string &json, const char *contains)
{
    const app_config::ParseResult r = parse(json);
    TEST_ASSERT_FALSE_MESSAGE(r.ok, json.substr(0, 160).c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.normalized.empty(), "no normalized text on error");
    TEST_ASSERT_TRUE_MESSAGE(r.error.find(contains) != std::string::npos,
                             (std::string("error '") + r.error + "' should contain '" + contains + "'").c_str());
}

}  // namespace

static void test_pair_achievability_boundaries_and_direct_frequency_ceiling(void)
{
    struct Row {
        uint8_t bits;
        uint32_t lowest, highest;
    };
    const Row rows[] = {{1, 39063, 40000000}, {2, 19532, 20039138}, {3, 9766, 10019569}, {7, 611, 626223}, {8, 306, 313111},
                        {10, 77, 78277}, {12, 20, 19569}, {16, 2, 1223}, {20, 1, 76}};
    for (const Row &r : rows) {
        TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::Ok), static_cast<int>(check_pwm_pair(r.lowest, r.bits)));
        TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::Ok), static_cast<int>(check_pwm_pair(r.highest, r.bits)));
        if (r.lowest > 1) {
            TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooSlow), static_cast<int>(check_pwm_pair(r.lowest - 1, r.bits)));
        }
        if (r.highest < 40000000) {
            TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(r.highest + 1, r.bits)));
        }
    }
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(40000001, 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooFast), static_cast<int>(check_pwm_pair(20000000, 3)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(PwmPairStatus::TooSlow), static_cast<int>(check_pwm_pair(1, 1)));
    TEST_ASSERT_TRUE(check_pwm_pair(0, 10) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(1000, 0) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(1000, 21) != PwmPairStatus::Ok);
    TEST_ASSERT_TRUE(check_pwm_pair(0xFFFFFFFFu, 20) != PwmPairStatus::Ok);
}

static void test_pair_rule_matches_the_counter_clock_window_over_a_wide_sweep(void)
{
    for (uint8_t bits = 1; bits <= 20; ++bits) {
        for (uint32_t frequency = 1; frequency <= 200000; frequency += (frequency < 5000 ? 1 : 37)) {
            const uint64_t counts = static_cast<uint64_t>(frequency) << bits;
            const bool expected = counts >= 78126 && counts <= 80156555;
            TEST_ASSERT_EQUAL_INT(expected, check_pwm_pair(frequency, bits) == PwmPairStatus::Ok);
        }
    }
}

static void test_shared_pwm_pair_is_validated_once_and_invalid_pairs_are_rejected(void)
{
    expect_error(pwm_doc({pwm_pin("D25", 0)}, R"({"frequency_hz":20000000,"resolution_bits":3})"),
                 "pwm: frequency_hz 20000000 with resolution_bits 3 cannot be achieved");
    expect_error(pwm_doc({pwm_pin("D25", 0)}, R"({"frequency_hz":1000,"resolution_bits":1})"),
                 "pwm: frequency_hz 1000 with resolution_bits 1 cannot be achieved");
    expect_error(pwm_doc({pwm_pin("D25", 0)}, R"({"frequency_hz":40000001,"resolution_bits":1})"),
                 "frequency_hz out of range");
    expect_error(pwm_doc({pwm_pin("D25", 0)}, R"({"frequency_hz":1000,"resolution_bits":21})"),
                 "resolution_bits out of range");

    const auto shared = parse(pwm_doc({pwm_pin("D25", 0), pwm_pin("D26", 1, 512)}));
    TEST_ASSERT_TRUE_MESSAGE(shared.ok, shared.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(1000u, shared.config.pwm.frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(10, shared.config.pwm.resolution_bits);
    TEST_ASSERT_TRUE(shared.normalized.find(R"("D26":{"function":"pwm","name":"p1","initial_value":512})") != std::string::npos);
}

static void test_eight_channel_limit_and_board_table_order(void)
{
    std::vector<std::string> eight;
    for (unsigned i = 0; i < 8; ++i) {
        eight.push_back(pwm_pin(kPwmPins[i], i));
    }
    const auto accepted = parse(pwm_doc(eight));
    TEST_ASSERT_TRUE_MESSAGE(accepted.ok, accepted.error.c_str());

    std::vector<std::string> nine = eight;
    nine.push_back(pwm_pin(kPwmPins[8], 8));
    expect_error(pwm_doc(nine), "D13: PWM channel limit exceeded: at most 8 PWM pins are supported");
    std::vector<std::string> reversed(nine.rbegin(), nine.rend());
    expect_error(pwm_doc(reversed), "D13: PWM channel limit exceeded");
}

static void test_gpio_and_adc_rules_are_still_the_board_rules(void)
{
    int adc_capable = 0;
    for (const board::Pin &p : board::kPins) {
        adc_capable += board::check_function(p, board::Function::Adc) == board::Status::Ok;
    }
    TEST_ASSERT_EQUAL_INT(6, adc_capable);
    expect_error(pwm_doc({pwm_pin("D35", 0)}), "D35 is input-only and does not support pwm");
    expect_error(pwm_doc({pwm_pin("D2", 0)}), "D2 is a reserved boot-strapping pin");
    expect_error(pwm_doc({pwm_pin("RX0", 0)}), "RX0 is reserved for the UART0 console");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pair_achievability_boundaries_and_direct_frequency_ceiling);
    RUN_TEST(test_pair_rule_matches_the_counter_clock_window_over_a_wide_sweep);
    RUN_TEST(test_shared_pwm_pair_is_validated_once_and_invalid_pairs_are_rejected);
    RUN_TEST(test_eight_channel_limit_and_board_table_order);
    RUN_TEST(test_gpio_and_adc_rules_are_still_the_board_rules);
    return UNITY_END();
}

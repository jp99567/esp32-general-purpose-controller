#include "unity.h"

#include "block_filter.hpp"

#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

using block_filter::BlockFilter;
using block_filter::normalize_median_length;
using block_filter::validate_average_length;
using block_filter::validate_threshold;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

// Compile-time evidence for the PLAN edge cases, and the exact types the BlockFilter constructor takes.
static_assert(*normalize_median_length(254) == 255);
static_assert(*normalize_median_length(1) == 1);
static_assert(*normalize_median_length(255) == 255);
static_assert(!normalize_median_length(0) && !normalize_median_length(-1) && !normalize_median_length(256));
static_assert(*validate_average_length(65535) == 65535 && !validate_average_length(65536));
static_assert(*validate_threshold(2147483646) == 2147483646u && !validate_threshold(2147483647));
static_assert(std::is_same_v<std::remove_cvref_t<decltype(*normalize_median_length(1))>, uint8_t>);
static_assert(std::is_same_v<std::remove_cvref_t<decltype(*validate_average_length(1))>, uint16_t>);
static_assert(std::is_constructible_v<BlockFilter, uint8_t, uint16_t>);

static void test_median_length_accepts_both_ends_of_the_range(void)
{
    TEST_ASSERT_TRUE(normalize_median_length(1).has_value());
    TEST_ASSERT_EQUAL_UINT8(1, *normalize_median_length(1));      // 1 stays 1
    TEST_ASSERT_EQUAL_UINT8(255, *normalize_median_length(255));  // 255 stays 255
}

static void test_even_median_length_is_increased_by_one_after_the_range_check(void)
{
    TEST_ASSERT_EQUAL_UINT8(255, *normalize_median_length(254));  // PLAN edge case
    TEST_ASSERT_EQUAL_UINT8(3, *normalize_median_length(2));
    TEST_ASSERT_EQUAL_UINT8(5, *normalize_median_length(4));
    TEST_ASSERT_EQUAL_UINT8(3, *normalize_median_length(3));      // odd values are unchanged
    TEST_ASSERT_EQUAL_UINT8(253, *normalize_median_length(253));
    // Every accepted value is odd, within 1..255, and equal to N or N + 1.
    for (int64_t n = 1; n <= 255; ++n) {
        const auto v = normalize_median_length(n);
        TEST_ASSERT_TRUE(v.has_value());
        TEST_ASSERT_EQUAL_INT64(n % 2 == 0 ? n + 1 : n, *v);
        TEST_ASSERT_EQUAL_INT64(1, *v % 2);
    }
}

static void test_median_length_rejects_zero_negative_and_out_of_range(void)
{
    for (const int64_t n : {int64_t{0}, int64_t{-1}, int64_t{-2}, int64_t{-255}, int64_t{-256}, int64_t{256}, int64_t{257},
                            int64_t{510}, int64_t{511}, int64_t{512}, int64_t{65536}, int64_t{65537}}) {
        TEST_ASSERT_FALSE_MESSAGE(normalize_median_length(n).has_value(), "must be rejected");
    }
}

static void test_median_length_rejects_values_that_would_wrap_into_the_valid_range(void)
{
    // Narrowing to uint8_t first would turn these into 1, 255, 1, 255 or 3: all must be rejected instead.
    const int64_t wrapping[] = {257, 511, 513, 256 * 100 + 1, -255, -1, 65537, 4294967297LL, 4294967296LL + 255,
                                (int64_t{1} << 40) + 3};
    for (const int64_t n : wrapping) {
        TEST_ASSERT_NOT_EQUAL_MESSAGE(0, static_cast<uint8_t>(n), "sanity: narrowing would give a valid-looking N");
        TEST_ASSERT_FALSE_MESSAGE(normalize_median_length(n).has_value(), "must be rejected, not wrapped");
    }
    TEST_ASSERT_FALSE(normalize_median_length(std::numeric_limits<int64_t>::min()).has_value());
    TEST_ASSERT_FALSE(normalize_median_length(std::numeric_limits<int64_t>::max()).has_value());
    TEST_ASSERT_FALSE(normalize_median_length(std::numeric_limits<int32_t>::min()).has_value());
    TEST_ASSERT_FALSE(normalize_median_length(std::numeric_limits<int32_t>::max()).has_value());
}

static void test_median_length_accepts_exactly_1_to_255_over_a_wide_sweep(void)
{
    for (int64_t n = -70000; n <= 70000; ++n) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(n >= 1 && n <= 255, normalize_median_length(n).has_value(), "accepted iff 1..255");
    }
}

static void test_average_length_accepts_both_ends_of_the_range(void)
{
    TEST_ASSERT_EQUAL_UINT16(1, *validate_average_length(1));
    TEST_ASSERT_EQUAL_UINT16(2, *validate_average_length(2));
    TEST_ASSERT_EQUAL_UINT16(65534, *validate_average_length(65534));
    TEST_ASSERT_EQUAL_UINT16(65535, *validate_average_length(65535));
}

static void test_average_length_rejects_zero_negative_and_out_of_range(void)
{
    for (const int64_t m : {int64_t{0}, int64_t{-1}, int64_t{-65535}, int64_t{-65536}, int64_t{65536}, int64_t{65537},
                            int64_t{131071}, int64_t{131072}, int64_t{131073}}) {
        TEST_ASSERT_FALSE_MESSAGE(validate_average_length(m).has_value(), "must be rejected");
    }
}

static void test_average_length_rejects_values_that_would_wrap_into_the_valid_range(void)
{
    // Narrowing to uint16_t first would turn 65537 into 1, 131073 into 1, -65535 into 1, 2^32 + 1 into 1.
    for (const int64_t m : {int64_t{65537}, int64_t{131073}, int64_t{-65535}, int64_t{-1}, int64_t{4294967297LL},
                            int64_t{4294967296LL + 65535}, (int64_t{1} << 40) + 7}) {
        TEST_ASSERT_FALSE_MESSAGE(validate_average_length(m).has_value(), "must be rejected, not wrapped");
    }
    TEST_ASSERT_FALSE(validate_average_length(std::numeric_limits<int64_t>::min()).has_value());
    TEST_ASSERT_FALSE(validate_average_length(std::numeric_limits<int64_t>::max()).has_value());
    TEST_ASSERT_FALSE(validate_average_length(std::numeric_limits<int32_t>::min()).has_value());
    TEST_ASSERT_FALSE(validate_average_length(std::numeric_limits<int32_t>::max()).has_value());
}

static void test_average_length_accepts_exactly_1_to_65535_over_a_wide_sweep(void)
{
    for (int64_t m = -140000; m <= 140000; ++m) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(m >= 1 && m <= 65535, validate_average_length(m).has_value(), "accepted iff 1..65535");
    }
}

static void test_threshold_accepts_both_ends_and_has_default_zero(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, block_filter::kDefaultThreshold);
    TEST_ASSERT_TRUE(validate_threshold(block_filter::kDefaultThreshold).has_value());
    TEST_ASSERT_EQUAL_UINT32(0u, *validate_threshold(0));
    TEST_ASSERT_EQUAL_UINT32(1u, *validate_threshold(1));
    TEST_ASSERT_EQUAL_UINT32(4095u, *validate_threshold(4095));
    TEST_ASSERT_EQUAL_UINT32(2147483645u, *validate_threshold(2147483645LL));
    TEST_ASSERT_EQUAL_UINT32(2147483646u, *validate_threshold(2147483646LL));  // INT_MAX - 1
    TEST_ASSERT_EQUAL_INT64(std::numeric_limits<int>::max() - 1, block_filter::kMaxThreshold);
}

static void test_threshold_rejects_negative_and_larger_inputs(void)
{
    for (const int64_t h : {int64_t{-1}, int64_t{-2}, int64_t{-2147483647LL}, int64_t{-2147483648LL},
                            int64_t{2147483647LL},   // INT_MAX: what cJSON saturates huge values to
                            int64_t{2147483648LL}, int64_t{4294967295LL}}) {
        TEST_ASSERT_FALSE_MESSAGE(validate_threshold(h).has_value(), "must be rejected");
    }
    // Would wrap to 0, 1 or a small value in 32 bits.
    for (const int64_t h : {int64_t{4294967296LL}, int64_t{4294967297LL}, (int64_t{1} << 40) + 5}) {
        TEST_ASSERT_FALSE_MESSAGE(validate_threshold(h).has_value(), "must be rejected, not wrapped");
    }
    TEST_ASSERT_FALSE(validate_threshold(std::numeric_limits<int64_t>::min()).has_value());
    TEST_ASSERT_FALSE(validate_threshold(std::numeric_limits<int64_t>::max()).has_value());
}

static void test_validated_lengths_construct_the_existing_filter(void)
{
    // N = 4 is normalized to 5; M = 2. Block medians: {9,1,5,3,7} -> 5 and {2,2,2,2,2} -> 2; average 3 (7/2 truncated).
    const auto n = normalize_median_length(4);
    const auto m = validate_average_length(2);
    TEST_ASSERT_TRUE(n.has_value() && m.has_value());
    TEST_ASSERT_EQUAL_UINT8(5, *n);
    BlockFilter f(*n, *m);
    const std::vector<uint16_t> stream = {9, 1, 5, 3, 7, 2, 2, 2, 2, 2};
    for (std::size_t i = 0; i < stream.size(); ++i) {
        const bool done = f.add_sample(stream[i]);
        TEST_ASSERT_EQUAL_INT(i + 1 == 10, done);  // result exactly on sample N x M = 10
    }
    TEST_ASSERT_EQUAL_UINT16(3, f.latest());
}

static void test_validated_extremes_construct_the_existing_filter(void)
{
    // N = 254 -> 255 with M = 1: the result appears exactly on sample 255, not on 254.
    BlockFilter a(*normalize_median_length(254), *validate_average_length(1));
    for (int i = 1; i <= 255; ++i) {
        TEST_ASSERT_EQUAL_INT(i == 255, a.add_sample(static_cast<uint16_t>(i % 4096)));
    }
    TEST_ASSERT_EQUAL_UINT16(128, a.latest());  // median of 1..255

    // N = 1, M = 65535 at raw 4095 (the largest accepted M) still works through the validated values.
    BlockFilter b(*normalize_median_length(1), *validate_average_length(65535));
    unsigned completions = 0;
    for (int i = 0; i < 65535; ++i) {
        completions += b.add_sample(4095);
    }
    TEST_ASSERT_EQUAL_UINT32(1u, completions);
    TEST_ASSERT_EQUAL_UINT16(4095, b.latest());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_median_length_accepts_both_ends_of_the_range);
    RUN_TEST(test_even_median_length_is_increased_by_one_after_the_range_check);
    RUN_TEST(test_median_length_rejects_zero_negative_and_out_of_range);
    RUN_TEST(test_median_length_rejects_values_that_would_wrap_into_the_valid_range);
    RUN_TEST(test_median_length_accepts_exactly_1_to_255_over_a_wide_sweep);
    RUN_TEST(test_average_length_accepts_both_ends_of_the_range);
    RUN_TEST(test_average_length_rejects_zero_negative_and_out_of_range);
    RUN_TEST(test_average_length_rejects_values_that_would_wrap_into_the_valid_range);
    RUN_TEST(test_average_length_accepts_exactly_1_to_65535_over_a_wide_sweep);
    RUN_TEST(test_threshold_accepts_both_ends_and_has_default_zero);
    RUN_TEST(test_threshold_rejects_negative_and_larger_inputs);
    RUN_TEST(test_validated_lengths_construct_the_existing_filter);
    RUN_TEST(test_validated_extremes_construct_the_existing_filter);
    return UNITY_END();
}

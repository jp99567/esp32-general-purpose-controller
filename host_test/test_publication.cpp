#include "unity.h"

#include "block_filter.hpp"
#include "publication.hpp"

#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

using block_filter::BlockFilter;
using block_filter::PublicationTracker;

static_assert(std::is_trivially_copyable_v<PublicationTracker>);
static_assert(std::is_trivially_destructible_v<PublicationTracker>);

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_baseline_starts_at_zero(void)
{
    PublicationTracker t(0);
    TEST_ASSERT_EQUAL_UINT16(0, t.baseline());
    TEST_ASSERT_FALSE(t.should_publish(0));  // equal to the baseline: nothing to publish, even with H = 0
    TEST_ASSERT_TRUE(t.should_publish(1));
}

static void test_h_zero_publishes_any_change_and_nothing_else(void)
{
    PublicationTracker t(0);
    t.accepted(100);
    TEST_ASSERT_FALSE(t.should_publish(100));
    TEST_ASSERT_TRUE(t.should_publish(101));
    TEST_ASSERT_TRUE(t.should_publish(99));
    TEST_ASSERT_TRUE(t.should_publish(0));
    TEST_ASSERT_TRUE(t.should_publish(4095));
}

static void test_increases_decreases_and_equality_with_h(void)
{
    PublicationTracker t(5);
    t.accepted(100);
    TEST_ASSERT_FALSE(t.should_publish(100));
    TEST_ASSERT_FALSE(t.should_publish(105));  // difference == H: not published (strict)
    TEST_ASSERT_TRUE(t.should_publish(106));   // difference == H + 1
    TEST_ASSERT_FALSE(t.should_publish(95));   // decrease by exactly H
    TEST_ASSERT_TRUE(t.should_publish(94));    // decrease by H + 1
    TEST_ASSERT_FALSE(t.should_publish(103));
    TEST_ASSERT_FALSE(t.should_publish(97));
}

static void test_difference_is_widened_so_large_decreases_and_extremes_are_correct(void)
{
    // A decrease must not wrap: 0 - 4095 and 0 - 65535 are large differences, not small unsigned ones.
    PublicationTracker a(4094);
    a.accepted(4095);
    TEST_ASSERT_TRUE(a.should_publish(0));
    PublicationTracker b(4095);
    b.accepted(4095);
    TEST_ASSERT_FALSE(b.should_publish(0));  // difference 4095 == H

    PublicationTracker c(65534);
    c.accepted(65535);
    TEST_ASSERT_TRUE(c.should_publish(0));
    PublicationTracker d(65535);
    d.accepted(65535);
    TEST_ASSERT_FALSE(d.should_publish(0));
    PublicationTracker e(65534);
    TEST_ASSERT_TRUE(e.should_publish(65535));  // baseline 0, increase by 65535

    // The largest accepted H never lets a 16-bit result publish.
    PublicationTracker huge(2147483646u);
    TEST_ASSERT_FALSE(huge.should_publish(65535));
    PublicationTracker beyond(std::numeric_limits<uint32_t>::max());
    TEST_ASSERT_FALSE(beyond.should_publish(65535));
}

static void test_checking_never_changes_the_baseline(void)
{
    PublicationTracker t(2);
    t.accepted(50);
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_TRUE(t.should_publish(60));
        TEST_ASSERT_FALSE(t.should_publish(51));
        TEST_ASSERT_EQUAL_UINT16(50, t.baseline());
    }
}

static void test_baseline_moves_only_when_the_caller_reports_acceptance(void)
{
    PublicationTracker t(2);
    TEST_ASSERT_TRUE(t.should_publish(10));
    TEST_ASSERT_EQUAL_UINT16(0, t.baseline());  // not reported yet
    t.accepted(10);
    TEST_ASSERT_EQUAL_UINT16(10, t.baseline());
    TEST_ASSERT_FALSE(t.should_publish(10));
    TEST_ASSERT_FALSE(t.should_publish(12));
    TEST_ASSERT_TRUE(t.should_publish(13));
}

static void test_failed_publication_leaves_the_baseline_and_a_retry_still_publishes(void)
{
    PublicationTracker t(5);
    t.accepted(10);

    // Result 50 should be published; the enqueue fails, so the caller reports nothing.
    TEST_ASSERT_TRUE(t.should_publish(50));
    TEST_ASSERT_EQUAL_UINT16(10, t.baseline());

    // Retry of the same value: still recommended, because the baseline did not move.
    TEST_ASSERT_TRUE(t.should_publish(50));

    // The next result is compared with the last accepted value (10), not with the failed 50.
    TEST_ASSERT_TRUE(t.should_publish(52));
    TEST_ASSERT_TRUE(t.should_publish(16));   // difference 6 > 5
    TEST_ASSERT_FALSE(t.should_publish(15));  // difference 5 == H

    // The retry is accepted: now the baseline moves.
    t.accepted(52);
    TEST_ASSERT_EQUAL_UINT16(52, t.baseline());
    TEST_ASSERT_FALSE(t.should_publish(55));
    TEST_ASSERT_TRUE(t.should_publish(58));
}

static void test_flush_before_the_first_result_publishes_the_initial_zero_and_bypasses_the_threshold(void)
{
    BlockFilter filter(3, 2);
    PublicationTracker tracker(2147483646u);  // threshold that would block everything
    TEST_ASSERT_EQUAL_UINT16(0, filter.latest());
    TEST_ASSERT_FALSE(tracker.should_publish(filter.latest()));

    // Flush: take latest() (0 if none), publish it without consulting the threshold, report acceptance.
    const uint16_t flushed = filter.latest();
    TEST_ASSERT_EQUAL_UINT16(0, flushed);
    tracker.accepted(flushed);
    TEST_ASSERT_EQUAL_UINT16(0, tracker.baseline());

    // A failed flush enqueue changes nothing.
    PublicationTracker other(5);
    other.accepted(77);
    (void)other.baseline();
    TEST_ASSERT_EQUAL_UINT16(77, other.baseline());
}

static void test_flush_during_a_partial_block_uses_latest_and_leaves_the_filter_intact(void)
{
    const std::vector<uint16_t> stream = {10, 30, 20,  5, 90, 7,  1, 2};  // N = 3, M = 1: results 20 and 7, then partial
    BlockFilter flushed_filter(3, 1);
    BlockFilter reference(3, 1);
    PublicationTracker tracker(1000);  // the threshold would block every real change

    for (std::size_t i = 0; i < stream.size(); ++i) {
        const bool done = flushed_filter.add_sample(stream[i]);
        TEST_ASSERT_EQUAL_INT(reference.add_sample(stream[i]), done);

        if (i == 4) {
            // Mid-block (two samples of the second block seen): latest() is the first completed result, 20.
            TEST_ASSERT_EQUAL_UINT16(20, flushed_filter.latest());
            TEST_ASSERT_FALSE(tracker.should_publish(flushed_filter.latest()));  // threshold would block it...
            tracker.accepted(flushed_filter.latest());                           // ...the flush bypasses it
            TEST_ASSERT_EQUAL_UINT16(20, tracker.baseline());
        }
        TEST_ASSERT_EQUAL_UINT16(reference.latest(), flushed_filter.latest());  // flush never disturbs the filter
    }
    // The partial block {5, 90} completed with 7 as if nothing had happened: median {5, 90, 7} = 7.
    TEST_ASSERT_EQUAL_UINT16(7, flushed_filter.latest());
    TEST_ASSERT_EQUAL_UINT16(20, tracker.baseline());  // the baseline moved only because the flush was accepted
}

static void test_channels_keep_independent_baselines(void)
{
    PublicationTracker a(0);
    PublicationTracker b(0);
    a.accepted(10);
    TEST_ASSERT_EQUAL_UINT16(10, a.baseline());
    TEST_ASSERT_EQUAL_UINT16(0, b.baseline());
    TEST_ASSERT_TRUE(b.should_publish(10));
    TEST_ASSERT_FALSE(a.should_publish(10));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_baseline_starts_at_zero);
    RUN_TEST(test_h_zero_publishes_any_change_and_nothing_else);
    RUN_TEST(test_increases_decreases_and_equality_with_h);
    RUN_TEST(test_difference_is_widened_so_large_decreases_and_extremes_are_correct);
    RUN_TEST(test_checking_never_changes_the_baseline);
    RUN_TEST(test_baseline_moves_only_when_the_caller_reports_acceptance);
    RUN_TEST(test_failed_publication_leaves_the_baseline_and_a_retry_still_publishes);
    RUN_TEST(test_flush_before_the_first_result_publishes_the_initial_zero_and_bypasses_the_threshold);
    RUN_TEST(test_flush_during_a_partial_block_uses_latest_and_leaves_the_filter_intact);
    RUN_TEST(test_channels_keep_independent_baselines);
    return UNITY_END();
}

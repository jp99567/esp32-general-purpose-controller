#include "unity.h"

#include "debounce.hpp"

#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

using debounce::Debounce;

static_assert(std::is_trivially_copyable_v<Debounce>);
static_assert(debounce::kMaxScans == 2147483646);

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

// Feeds raw scans and returns the 1-based scan numbers at which the reported state changed.
std::vector<std::size_t> feed(Debounce &d, const std::vector<bool> &raw)
{
    std::vector<std::size_t> changes;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (d.update(raw[i])) {
            changes.push_back(i + 1);
        }
    }
    return changes;
}

// Independent reference model: run length of equal raw values; the state changes when a run of a differing
// value reaches K scans.
std::vector<std::size_t> reference_changes(const std::vector<bool> &raw, std::size_t k)
{
    std::vector<std::size_t> changes;
    bool state = false;
    std::size_t run = 0;
    bool run_value = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        run = (i > 0 && raw[i] == run_value) ? run + 1 : 1;
        run_value = raw[i];
        if (run_value != state && run >= k) {
            state = run_value;
            changes.push_back(i + 1);
        }
    }
    return changes;
}

}  // namespace

static void test_initial_state_is_zero_and_raw_zero_never_reports(void)
{
    Debounce d(3);
    TEST_ASSERT_FALSE(d.state());
    for (int i = 0; i < 100; ++i) {
        TEST_ASSERT_FALSE(d.update(false));
        TEST_ASSERT_FALSE(d.state());
    }
}

static void test_count_of_one_accepts_immediately(void)
{
    Debounce d(1);
    TEST_ASSERT_TRUE(d.update(true));
    TEST_ASSERT_TRUE(d.state());
    TEST_ASSERT_FALSE(d.update(true));
    TEST_ASSERT_TRUE(d.update(false));
    TEST_ASSERT_FALSE(d.state());
    TEST_ASSERT_TRUE(d.update(true));
}

static void test_count_k_accepts_only_after_k_consecutive_scans(void)
{
    Debounce d(3);
    TEST_ASSERT_FALSE(d.update(true));
    TEST_ASSERT_FALSE(d.state());
    TEST_ASSERT_FALSE(d.update(true));
    TEST_ASSERT_FALSE(d.state());
    TEST_ASSERT_TRUE(d.update(true));  // third consecutive scan
    TEST_ASSERT_TRUE(d.state());
    // Going back to 0 needs three consecutive zeros as well.
    TEST_ASSERT_FALSE(d.update(false));
    TEST_ASSERT_FALSE(d.update(false));
    TEST_ASSERT_TRUE(d.state());
    TEST_ASSERT_TRUE(d.update(false));
    TEST_ASSERT_FALSE(d.state());
}

static void test_a_differing_raw_value_restarts_the_count(void)
{
    Debounce d(3);
    const std::vector<bool> raw = {true, true, false, true, true, true};
    const std::vector<std::size_t> changes = feed(d, raw);
    TEST_ASSERT_EQUAL_UINT32(1u, changes.size());
    TEST_ASSERT_EQUAL_UINT32(6u, changes[0]);  // not 3: the zero at scan 3 restarted the count
    TEST_ASSERT_TRUE(d.state());
}

static void test_unstable_sequences_never_change_the_state(void)
{
    Debounce d(3);
    for (int i = 0; i < 1000; ++i) {
        // 1,1,0 repeated: the run of ones never reaches 3.
        TEST_ASSERT_FALSE(d.update(true));
        TEST_ASSERT_FALSE(d.update(true));
        TEST_ASSERT_FALSE(d.update(false));
        TEST_ASSERT_FALSE(d.state());
    }
    // Same from state 1 with runs of zeros that stay too short.
    Debounce e(2);
    TEST_ASSERT_FALSE(e.update(true));
    TEST_ASSERT_TRUE(e.update(true));
    for (int i = 0; i < 1000; ++i) {
        TEST_ASSERT_FALSE(e.update(false));
        TEST_ASSERT_FALSE(e.update(true));
        TEST_ASSERT_TRUE(e.state());
    }
}

static void test_flush_reports_the_current_debounced_state_without_changing_it(void)
{
    Debounce d(3);
    TEST_ASSERT_FALSE(d.state());
    d.update(true);
    d.update(true);
    TEST_ASSERT_FALSE(d.state());  // candidate pending: the reported state is still 0
    for (int i = 0; i < 5; ++i) {
        (void)d.state();
    }
    TEST_ASSERT_TRUE(d.update(true));  // reads did not disturb the count
    TEST_ASSERT_TRUE(d.state());
    TEST_ASSERT_TRUE(d.state());
}

static void test_matches_the_reference_model_on_pseudo_random_scans(void)
{
    for (std::size_t k = 1; k <= 5; ++k) {
        for (const uint32_t bias : {2u, 3u, 5u}) {  // different run lengths
            uint32_t state = static_cast<uint32_t>(k * 7919u + bias);
            std::vector<bool> raw;
            bool value = false;
            for (int i = 0; i < 20000; ++i) {
                state = state * 1664525u + 1013904223u;
                if ((state >> 16) % bias == 0) {
                    value = !value;
                }
                raw.push_back(value);
            }
            Debounce d(static_cast<uint32_t>(k));
            const std::vector<std::size_t> got = feed(d, raw);
            const std::vector<std::size_t> want = reference_changes(raw, k);
            TEST_ASSERT_EQUAL_UINT32(want.size(), got.size());
            for (std::size_t i = 0; i < want.size(); ++i) {
                TEST_ASSERT_EQUAL_UINT32(want[i], got[i]);
            }
        }
    }
}

static void test_independent_instances(void)
{
    Debounce a(2);
    Debounce b(4);
    for (int i = 0; i < 3; ++i) {
        a.update(true);
        b.update(true);
    }
    TEST_ASSERT_TRUE(a.state());   // accepted at scan 2
    TEST_ASSERT_FALSE(b.state());  // needs 4
    TEST_ASSERT_TRUE(b.update(true));
    TEST_ASSERT_TRUE(b.state());
}

static void test_maximum_count_boundary(void)
{
    // K = 2,147,483,646 (INT_MAX - 1): K - 1 scans change nothing, the K-th scan changes the state, no wrap-around.
    const uint32_t k = static_cast<uint32_t>(debounce::kMaxScans);
    Debounce d(k);
    for (uint32_t i = 1; i < k; ++i) {
        if (d.update(true)) {
            TEST_FAIL_MESSAGE("state changed before the K-th scan");
        }
    }
    TEST_ASSERT_FALSE(d.state());
    TEST_ASSERT_TRUE(d.update(true));
    TEST_ASSERT_TRUE(d.state());
    TEST_ASSERT_FALSE(d.update(true));  // the counter restarted cleanly
}

static void test_scan_count_validation(void)
{
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(0).has_value());
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(-1).has_value());
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(std::numeric_limits<int>::min()).has_value());
    TEST_ASSERT_EQUAL_UINT32(1u, *debounce::validate_debounce_scans(1));
    TEST_ASSERT_EQUAL_UINT32(3u, *debounce::validate_debounce_scans(3));
    TEST_ASSERT_EQUAL_UINT32(2147483646u, *debounce::validate_debounce_scans(2147483646LL));  // maximum
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(2147483647LL).has_value());           // INT_MAX: cJSON saturation
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(2147483648LL).has_value());
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(4294967296LL).has_value());  // would wrap to 0
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(4294967297LL).has_value());  // would wrap to 1
    TEST_ASSERT_FALSE(debounce::validate_debounce_scans(std::numeric_limits<int64_t>::max()).has_value());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_zero_and_raw_zero_never_reports);
    RUN_TEST(test_count_of_one_accepts_immediately);
    RUN_TEST(test_count_k_accepts_only_after_k_consecutive_scans);
    RUN_TEST(test_a_differing_raw_value_restarts_the_count);
    RUN_TEST(test_unstable_sequences_never_change_the_state);
    RUN_TEST(test_flush_reports_the_current_debounced_state_without_changing_it);
    RUN_TEST(test_matches_the_reference_model_on_pseudo_random_scans);
    RUN_TEST(test_independent_instances);
    RUN_TEST(test_maximum_count_boundary);
    RUN_TEST(test_scan_count_validation);
    return UNITY_END();
}

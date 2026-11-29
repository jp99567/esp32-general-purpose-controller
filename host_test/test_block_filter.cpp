#include "unity.h"

#include "block_filter.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <type_traits>
#include <vector>

using block_filter::BlockFilter;

// The filter holds all its state inline: no owning pointers, no heap (acceptance: preallocated buffers only).
static_assert(std::is_trivially_copyable_v<BlockFilter>);
static_assert(std::is_trivially_destructible_v<BlockFilter>);
static_assert(sizeof(BlockFilter) >= 2 * block_filter::kMaxMedianLength);

// Counts global allocations so a test can show that sample ingestion allocates nothing.
static unsigned g_new_calls = 0;

void *operator new(std::size_t size)
{
    ++g_new_calls;
    if (void *p = std::malloc(size ? size : 1)) {
        return p;
    }
    std::abort();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

// Independent reference model (std::sort, 64-bit sums), not sharing code with the implementation.
std::vector<uint32_t> reference_results(const std::vector<uint16_t> &stream, std::size_t n, std::size_t m)
{
    std::vector<uint32_t> results;
    uint64_t sum = 0;
    std::size_t medians = 0;
    for (std::size_t pos = 0; pos + n <= stream.size(); pos += n) {
        std::vector<uint16_t> block(stream.begin() + static_cast<std::ptrdiff_t>(pos),
                                    stream.begin() + static_cast<std::ptrdiff_t>(pos + n));
        std::sort(block.begin(), block.end());
        sum += block[n / 2];
        if (++medians == m) {
            results.push_back(static_cast<uint32_t>(sum / m));
            sum = 0;
            medians = 0;
        }
    }
    return results;
}

// Feeds a stream and returns the 1-based positions at which a result was reported, checking latest() each time.
std::vector<std::size_t> feed_all(BlockFilter &f, const std::vector<uint16_t> &stream,
                                  std::vector<uint32_t> &latest_at_completion)
{
    std::vector<std::size_t> positions;
    for (std::size_t i = 0; i < stream.size(); ++i) {
        if (f.add_sample(stream[i])) {
            positions.push_back(i + 1);
            latest_at_completion.push_back(f.latest());
        }
    }
    return positions;
}

uint16_t lcg_sample(uint32_t &state)
{
    state = state * 1664525u + 1013904223u;
    return static_cast<uint16_t>((state >> 16) & 0x0FFF);  // 0..4095
}

std::vector<uint16_t> lcg_stream(uint32_t seed, std::size_t length)
{
    std::vector<uint16_t> s;
    for (std::size_t i = 0; i < length; ++i) {
        s.push_back(lcg_sample(seed));
    }
    return s;
}

}  // namespace

static void test_initial_result_is_zero_and_partial_input_never_reports(void)
{
    BlockFilter f(3, 2);
    TEST_ASSERT_EQUAL_UINT16(0, f.latest());
    // N x M = 6 samples per result: nothing is reported or changed by samples 1..5.
    const uint16_t first[] = {4095, 4095, 4095, 4095, 4095};
    for (const uint16_t v : first) {
        TEST_ASSERT_FALSE(f.add_sample(v));
        TEST_ASSERT_EQUAL_UINT16(0, f.latest());  // the first block's median (4095) is not a result yet
    }
    TEST_ASSERT_TRUE(f.add_sample(4095));
    TEST_ASSERT_EQUAL_UINT16(4095, f.latest());

    // A partial second cycle leaves the previous result untouched.
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_FALSE(f.add_sample(0));
        TEST_ASSERT_EQUAL_UINT16(4095, f.latest());
    }
    TEST_ASSERT_TRUE(f.add_sample(0));
    TEST_ASSERT_EQUAL_UINT16(0, f.latest());
}

static void test_result_exactly_on_sample_n_times_m_across_successive_cycles(void)
{
    // N = 3, M = 2. Medians per cycle: (5,4) -> 4 (9/2 truncated), (7,3) -> 5, (75,1) -> 38.
    const std::vector<uint16_t> stream = {5, 1, 9, 2, 8, 4,  7, 7, 7, 0, 10, 3,  100, 50, 75, 1, 1, 2};
    BlockFilter f(3, 2);
    std::vector<uint32_t> latest;
    const std::vector<std::size_t> positions = feed_all(f, stream, latest);

    TEST_ASSERT_EQUAL_UINT32(3u, positions.size());
    TEST_ASSERT_EQUAL_UINT32(6u, positions[0]);
    TEST_ASSERT_EQUAL_UINT32(12u, positions[1]);
    TEST_ASSERT_EQUAL_UINT32(18u, positions[2]);
    TEST_ASSERT_EQUAL_UINT32(4u, latest[0]);
    TEST_ASSERT_EQUAL_UINT32(5u, latest[1]);
    TEST_ASSERT_EQUAL_UINT32(38u, latest[2]);
}

static void test_blocks_are_non_overlapping_and_do_not_leak_into_each_other(void)
{
    // N = 3, M = 1. A sliding median would give different values; stale buffer contents must not be used.
    const std::vector<uint16_t> stream = {4095, 4095, 4095,  0, 0, 0,  1, 4095, 2,  5, 5, 0};
    BlockFilter f(3, 1);
    std::vector<uint32_t> latest;
    const std::vector<std::size_t> positions = feed_all(f, stream, latest);
    TEST_ASSERT_EQUAL_UINT32(4u, positions.size());
    TEST_ASSERT_EQUAL_UINT32(4095u, latest[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, latest[1]);
    TEST_ASSERT_EQUAL_UINT32(2u, latest[2]);
    TEST_ASSERT_EQUAL_UINT32(5u, latest[3]);
    for (std::size_t i = 0; i < positions.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32((i + 1) * 3u, positions[i]);
    }
}

static void test_n_equals_m_equals_1_reports_every_sample(void)
{
    BlockFilter f(1, 1);
    TEST_ASSERT_EQUAL_UINT16(0, f.latest());
    for (const uint16_t v : {0, 4095, 17, 17, 0, 1}) {
        TEST_ASSERT_TRUE(f.add_sample(v));
        TEST_ASSERT_EQUAL_UINT16(v, f.latest());
    }
}

static void test_average_truncates_toward_zero(void)
{
    // N = 1, M = 3: the medians are the samples themselves.
    struct Group {
        uint16_t a, b, c, expected;
    };
    const Group groups[] = {
        {1, 1, 2, 1},          // 4/3 = 1.33
        {10, 10, 11, 10},      // 31/3 = 10.33
        {0, 0, 1, 0},          // 1/3
        {4095, 4095, 4094, 4094},  // 12284/3 = 4094.67 (truncated, not rounded)
        {7, 8, 9, 8},          // exact: 24/3
    };
    BlockFilter f(1, 3);
    for (const Group &g : groups) {
        TEST_ASSERT_FALSE(f.add_sample(g.a));
        TEST_ASSERT_FALSE(f.add_sample(g.b));
        TEST_ASSERT_TRUE(f.add_sample(g.c));
        TEST_ASSERT_EQUAL_UINT16(g.expected, f.latest());
    }
}

static void test_m_65535_at_raw_4095_does_not_overflow(void)
{
    // 4095 * 65535 = 268,365,825 fits in the 32-bit sum; N = 1 then N = 3 (196,605 samples).
    for (const uint8_t n : {uint8_t{1}, uint8_t{3}}) {
        BlockFilter f(n, 65535);
        const std::size_t total = static_cast<std::size_t>(n) * 65535u;
        unsigned completions = 0;
        for (std::size_t i = 1; i <= total; ++i) {
            const bool done = f.add_sample(4095);
            completions += done;
            TEST_ASSERT_EQUAL_INT_MESSAGE(i == total, done, "result only on sample N x M");
        }
        TEST_ASSERT_EQUAL_UINT32(1u, completions);
        TEST_ASSERT_EQUAL_UINT16(4095, f.latest());
    }
}

static void test_m_65535_with_mixed_values_matches_the_reference(void)
{
    std::vector<uint16_t> stream;
    for (std::size_t i = 0; i < 65535; ++i) {
        stream.push_back(i % 2 == 0 ? 4095 : 4094);
    }
    BlockFilter f(1, 65535);
    std::vector<uint32_t> latest;
    feed_all(f, stream, latest);
    const uint64_t expected_sum = 32768ull * 4095 + 32767ull * 4094;
    TEST_ASSERT_EQUAL_UINT32(1u, latest.size());
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(expected_sum / 65535), latest[0]);
    TEST_ASSERT_EQUAL_UINT32(reference_results(stream, 1, 65535)[0], latest[0]);
}

static void test_maximum_median_length_255(void)
{
    // A permutation of 0..254 has median 127; two blocks of N = 255 make one result with M = 2.
    std::vector<uint16_t> stream;
    for (unsigned i = 0; i < 255; ++i) {
        stream.push_back(static_cast<uint16_t>((i * 37u) % 255u));
    }
    for (unsigned i = 0; i < 255; ++i) {
        stream.push_back(1000);
    }
    BlockFilter f(255, 2);
    std::vector<uint32_t> latest;
    const std::vector<std::size_t> positions = feed_all(f, stream, latest);
    TEST_ASSERT_EQUAL_UINT32(1u, positions.size());
    TEST_ASSERT_EQUAL_UINT32(510u, positions[0]);
    TEST_ASSERT_EQUAL_UINT32((127u + 1000u) / 2u, latest[0]);  // 563

    // The median sits exactly at the middle with 128 and 127 equal values on either side.
    BlockFilter g(255, 1);
    for (int i = 0; i < 128; ++i) {
        g.add_sample(0);
    }
    for (int i = 0; i < 127; ++i) {
        g.add_sample(4095);
    }
    TEST_ASSERT_EQUAL_UINT16(0, g.latest());  // 128 zeros, 127 x 4095 -> median 0
    for (int i = 0; i < 127; ++i) {
        g.add_sample(0);
    }
    for (int i = 0; i < 128; ++i) {
        g.add_sample(4095);
    }
    TEST_ASSERT_EQUAL_UINT16(4095, g.latest());  // 127 zeros, 128 x 4095 -> median 4095
}

static void test_independent_instances_with_different_n_and_m(void)
{
    struct Channel {
        BlockFilter filter;
        std::size_t n, m;
        std::vector<uint16_t> stream;
        std::vector<uint32_t> reference;
        std::size_t completed = 0;
    };
    constexpr std::size_t kLength = 3000;
    std::vector<Channel> channels;
    channels.push_back({BlockFilter(3, 2), 3, 2, lcg_stream(1, kLength), {}, 0});
    channels.push_back({BlockFilter(5, 1), 5, 1, lcg_stream(2, kLength), {}, 0});
    channels.push_back({BlockFilter(1, 4), 1, 4, lcg_stream(3, kLength), {}, 0});
    channels.push_back({BlockFilter(3, 2), 3, 2, lcg_stream(4, kLength), {}, 0});  // same N/M, different data
    channels.push_back({BlockFilter(255, 1), 255, 1, lcg_stream(5, kLength), {}, 0});
    for (Channel &c : channels) {
        c.reference = reference_results(c.stream, c.n, c.m);
    }

    for (std::size_t pos = 0; pos < kLength; ++pos) {
        for (Channel &c : channels) {
            const bool done = c.filter.add_sample(c.stream[pos]);
            TEST_ASSERT_EQUAL_INT_MESSAGE(((pos + 1) % (c.n * c.m)) == 0, done, "result exactly on sample N x M");
            c.completed += done;
        }
        // After every round every instance still shows its own latest result, whatever the others did.
        for (const Channel &c : channels) {
            const uint32_t expected = c.completed == 0 ? 0u : c.reference[c.completed - 1];
            TEST_ASSERT_EQUAL_UINT32(expected, c.filter.latest());
        }
    }
    for (const Channel &c : channels) {
        TEST_ASSERT_EQUAL_UINT32(c.reference.size(), c.completed);
    }
}

static void test_reading_latest_does_not_disturb_partial_blocks(void)
{
    const std::vector<uint16_t> stream = lcg_stream(99, 2000);
    BlockFilter watched(5, 3);
    BlockFilter untouched(5, 3);
    for (const uint16_t v : stream) {
        const bool a = watched.add_sample(v);
        const uint16_t read_a = watched.latest();
        const uint16_t read_b = watched.latest();  // repeated reads
        const bool b = untouched.add_sample(v);
        TEST_ASSERT_EQUAL_INT(b, a);
        TEST_ASSERT_EQUAL_UINT16(read_a, read_b);
        TEST_ASSERT_EQUAL_UINT16(untouched.latest(), read_a);
    }
}

static void test_sample_ingestion_allocates_nothing(void)
{
    BlockFilter f(5, 7);
    const unsigned before = g_new_calls;
    uint32_t state = 12345;
    unsigned completions = 0;
    for (int i = 0; i < 200000; ++i) {
        completions += f.add_sample(lcg_sample(state));
    }
    TEST_ASSERT_EQUAL_UINT32(before, g_new_calls);
    TEST_ASSERT_EQUAL_UINT32(200000u / 35u, completions);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_result_is_zero_and_partial_input_never_reports);
    RUN_TEST(test_result_exactly_on_sample_n_times_m_across_successive_cycles);
    RUN_TEST(test_blocks_are_non_overlapping_and_do_not_leak_into_each_other);
    RUN_TEST(test_n_equals_m_equals_1_reports_every_sample);
    RUN_TEST(test_average_truncates_toward_zero);
    RUN_TEST(test_m_65535_at_raw_4095_does_not_overflow);
    RUN_TEST(test_m_65535_with_mixed_values_matches_the_reference);
    RUN_TEST(test_maximum_median_length_255);
    RUN_TEST(test_independent_instances_with_different_n_and_m);
    RUN_TEST(test_reading_latest_does_not_disturb_partial_blocks);
    RUN_TEST(test_sample_ingestion_allocates_nothing);
    return UNITY_END();
}

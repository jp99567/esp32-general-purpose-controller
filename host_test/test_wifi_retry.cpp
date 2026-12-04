#include "unity.h"
#include "../main/wifi_retry.hpp"
#include "../main/log_rate_limit.hpp"

extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_backoff_and_reset()
{
    wifi_lifecycle::Retry retry;
    const unsigned expected[] = {1, 2, 4, 8, 16, 30, 30, 30};
    for (unsigned value : expected) TEST_ASSERT_EQUAL_UINT(value, retry.next_seconds());
    retry.reset();
    TEST_ASSERT_EQUAL_UINT(1, retry.next_seconds());
}

static void test_log_rate_limit_wrap()
{
    LogRateLimit limit;
    TEST_ASSERT_TRUE(limit.allow(UINT32_MAX - 5, 10));
    TEST_ASSERT_FALSE(limit.allow(1, 10));
    TEST_ASSERT_TRUE(limit.allow(4, 10));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_backoff_and_reset);
    RUN_TEST(test_log_rate_limit_wrap);
    return UNITY_END();
}

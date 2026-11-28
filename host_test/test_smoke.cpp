#include "unity.h"
#include "cJSON.h"

#include <cstdint>

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_framework_runs(void)
{
    TEST_ASSERT_EQUAL_INT(4, 2 + 2);
}

// Wide arithmetic as required for the ADC average (PLAN §2.2): 4095 * 65535.
static void test_wide_sum_does_not_overflow(void)
{
    const uint32_t sum = 4095u * 65535u;
    TEST_ASSERT_EQUAL_UINT32(268365825u, sum);
}

// The real cJSON compiles on the host and parses a document.
static void test_cjson_parses_on_host(void)
{
    const char text[] = "{\"version\":1}";
    cJSON *root = cJSON_ParseWithLength(text, sizeof(text) - 1);
    TEST_ASSERT_NOT_NULL(root);
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    TEST_ASSERT_TRUE(cJSON_IsNumber(version));
    TEST_ASSERT_EQUAL_INT(1, version->valueint);
    cJSON_Delete(root);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_framework_runs);
    RUN_TEST(test_wide_sum_does_not_overflow);
    RUN_TEST(test_cjson_parses_on_host);
    return UNITY_END();
}

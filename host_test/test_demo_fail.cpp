#include "unity.h"

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_always_fails(void)
{
    TEST_ASSERT_EQUAL_INT(1, 2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_always_fails);
    return UNITY_END();
}

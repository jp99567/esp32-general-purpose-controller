#include "unity.h"
#include "../main/mqtt_fragment.hpp"

#include <string>

extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_fragmented_and_empty()
{
    mqtt_fragment::Buffer<8192> buffer;
    using Result = mqtt_fragment::Buffer<8192>::Result;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::More), static_cast<int>(buffer.begin(5, 1024, "ab", 2)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Complete), static_cast<int>(buffer.append(5, 2, "cde", 3)));
    TEST_ASSERT_EQUAL_UINT(5, buffer.size());
    TEST_ASSERT_EQUAL_STRING("abcde", buffer.data());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Complete), static_cast<int>(buffer.begin(0, 0, nullptr, 0)));
    TEST_ASSERT_EQUAL_STRING("", buffer.data());
}

static void test_bounds_and_inconsistent_fragments()
{
    mqtt_fragment::Buffer<8192> buffer;
    using Result = mqtt_fragment::Buffer<8192>::Result;
    std::string full(8192, 'x');
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Complete), static_cast<int>(buffer.begin(8192, 8192, full.data(), 8192)));
    TEST_ASSERT_EQUAL_UINT(8192, buffer.size());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.begin(8193, 8192, "x", 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.begin(1025, 1024, "x", 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.begin(-1, 8192, nullptr, 0)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::More), static_cast<int>(buffer.begin(3, 8192, "a", 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.append(3, 2, "b", 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.append(3, 1, "bc", 2)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::More), static_cast<int>(buffer.begin(3, 8192, "a", 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.append(4, 1, "bc", 2)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.begin(1, 8192, nullptr, 1)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Result::Invalid), static_cast<int>(buffer.begin(1, 8192, "xx", 2)));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_fragmented_and_empty);
    RUN_TEST(test_bounds_and_inconsistent_fragments);
    return UNITY_END();
}

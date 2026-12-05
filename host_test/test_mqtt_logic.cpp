#include "unity.h"
#include "../main/mqtt_logic.hpp"

#include <cstring>

extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_output_numbers()
{
    uint32_t value = 99;
    TEST_ASSERT_TRUE(mqtt_logic::parse_value("0", value));
    TEST_ASSERT_EQUAL_UINT32(0, value);
    TEST_ASSERT_TRUE(mqtt_logic::parse_value("4294967295", value));
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, value);
    for (const char *bad : {"", "-1", "+1", "1 ", "1.0", "4294967296", "00000000000"}) {
        TEST_ASSERT_FALSE(mqtt_logic::parse_value(bad, value));
    }
}

static void test_flush_threshold_and_inflight()
{
    app_config::Configuration config;
    config.pins[0].used = true;
    config.pins[0].function = board::Function::Adc;
    config.pins[0].threshold = 10;
    config.pins[1].used = true;
    config.pins[1].function = board::Function::DigitalInput;
    config.pins[2].used = true;
    config.pins[2].function = board::Function::DigitalOutput;
    mqtt_logic::Publications state(config);
    state.reconnect();
    TEST_ASSERT_TRUE(state.should_send(0, 0));
    TEST_ASSERT_TRUE(state.should_send(1, 0));
    TEST_ASSERT_FALSE(state.should_send(2, 0));
    state.accepted(0, 0, -1);
    TEST_ASSERT_TRUE(state.should_send(0, 0));
    state.accepted(0, 0, 10);
    state.accepted(1, 0, 11);
    TEST_ASSERT_FALSE(state.flushing());
    TEST_ASSERT_FALSE(state.should_send(0, 30));
    state.acknowledged(10);
    TEST_ASSERT_TRUE(state.should_send(0, 1));
    state.accepted(0, 1, 13);
    state.acknowledged(13);
    state.reconcile(0, 1);
    TEST_ASSERT_FALSE(state.should_send(0, 11));
    TEST_ASSERT_TRUE(state.should_send(0, 12));
    state.accepted(0, 0, 14);
    state.acknowledged(14);
    TEST_ASSERT_FALSE(state.should_send(0, 10));
    TEST_ASSERT_TRUE(state.should_send(0, 11));
    state.accepted(0, 11, 12);
    TEST_ASSERT_FALSE(state.should_send(0, 25));
    state.acknowledged(12);
    TEST_ASSERT_TRUE(state.should_send(0, 25));
    state.acknowledged(11);
    TEST_ASSERT_TRUE(state.should_send(1, 1));
    state.reconnect();
    TEST_ASSERT_TRUE(state.should_send(0, 11));
    TEST_ASSERT_TRUE(state.should_send(1, 0));
    state.accepted(0, 11, 20);
    state.flush_all();
    TEST_ASSERT_FALSE(state.should_send(0, 11));
    state.acknowledged(20);
    TEST_ASSERT_TRUE(state.should_send(0, 11));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_output_numbers);
    RUN_TEST(test_flush_threshold_and_inflight);
    return UNITY_END();
}

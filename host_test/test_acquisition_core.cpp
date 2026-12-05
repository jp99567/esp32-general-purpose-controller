#include "unity.h"
#include "acquisition_core.hpp"

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }

static void test_skip_slots_and_wrap()
{
    auto s = acquisition::skip_elapsed(100, 109, 10);
    TEST_ASSERT_EQUAL_UINT32(100, s.anchor);
    TEST_ASSERT_EQUAL_UINT32(0, s.skipped);
    s = acquisition::skip_elapsed(100, 130, 10);
    TEST_ASSERT_EQUAL_UINT32(130, s.anchor);
    TEST_ASSERT_EQUAL_UINT32(3, s.skipped);
    s = acquisition::skip_elapsed(UINT32_MAX - 4, 17, 10);
    TEST_ASSERT_EQUAL_UINT32(15, s.anchor);
    TEST_ASSERT_EQUAL_UINT32(2, s.skipped);
    s = acquisition::skip_elapsed(UINT32_MAX - 4, 4, 10);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX - 4, s.anchor);
    TEST_ASSERT_EQUAL_UINT32(0, s.skipped);
    s = acquisition::skip_elapsed(0, UINT32_MAX, 1);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, s.anchor);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, s.skipped);
}

static void test_independent_inputs_and_partial_blocks()
{
    app_config::Configuration config;
    auto &a = config.pins[index("D32")]; a.used = true; a.function = board::Function::Adc; a.median_length = 1; a.average_length = 2;
    auto &b = config.pins[index("D33")]; b.used = true; b.function = board::Function::Adc; b.median_length = 3; b.average_length = 1;
    auto &c = config.pins[index("D34")]; c.used = true; c.function = board::Function::Adc; c.median_length = 1; c.average_length = 1;
    auto &d = config.pins[index("D18")]; d.used = true; d.function = board::Function::DigitalInput; d.debounce_scans = 2;
    auto &out = config.pins[index("D19")]; out.used = true; out.function = board::Function::DigitalOutput;
    acquisition::Core core;
    TEST_ASSERT_TRUE(core.initialize(config));
    TEST_ASSERT_FALSE(core.initialize(config));
    TEST_ASSERT_FALSE(core.snapshot().inputs & (uint32_t{1} << index("D19")));
    TEST_ASSERT_EQUAL_UINT32(uint32_t{1} << index("D18"), core.snapshot().valid);
    core.adc_sample(index("D32"), 100);
    core.adc_sample(index("D33"), 50);
    core.adc_sample(index("D34"), 400);
    core.digital_sample(index("D18"), true);
    const auto partial = core.snapshot();
    TEST_ASSERT_EQUAL_UINT16(0, partial.values[index("D32")]);
    TEST_ASSERT_EQUAL_UINT16(0, partial.values[index("D33")]);
    TEST_ASSERT_EQUAL_UINT16(400, partial.values[index("D34")]);
    TEST_ASSERT_EQUAL_UINT16(0, partial.values[index("D18")]);
    TEST_ASSERT_EQUAL_UINT32((uint32_t{1} << index("D18")) | (uint32_t{1} << index("D34")), partial.valid);
    core.adc_sample(index("D32"), 300);
    core.adc_sample(index("D33"), 250);
    core.adc_sample(index("D33"), 150);
    core.digital_sample(index("D18"), true);
    TEST_ASSERT_EQUAL_UINT16(200, core.snapshot().values[index("D32")]);
    TEST_ASSERT_EQUAL_UINT16(150, core.snapshot().values[index("D33")]);
    TEST_ASSERT_EQUAL_UINT16(1, core.snapshot().values[index("D18")]);
    TEST_ASSERT_EQUAL_UINT32(core.snapshot().inputs, core.snapshot().valid);
    core.adc_sample(index("D34"), 4096);
    TEST_ASSERT_EQUAL_UINT16(400, core.snapshot().values[index("D34")]);
    TEST_ASSERT_EQUAL_UINT32(core.snapshot().inputs, core.snapshot().valid);
}

static void test_invalid_configuration_rejected()
{
    app_config::Configuration config;
    auto &p = config.pins[index("D4")]; p.used = true; p.function = board::Function::Adc; p.median_length = 1; p.average_length = 1;
    acquisition::Core core;
    TEST_ASSERT_FALSE(core.initialize(config));
    p.used = false;
    auto &a = config.pins[index("D34")]; a.used = true; a.function = board::Function::Adc; a.median_length = 2; a.average_length = 1;
    acquisition::Core bad_length;
    TEST_ASSERT_FALSE(bad_length.initialize(config));
}

static void test_first_zero_requires_a_complete_block()
{
    app_config::Configuration config;
    const auto pin = index("D34");
    auto &adc = config.pins[pin];
    adc.used = true; adc.function = board::Function::Adc; adc.median_length = 1; adc.average_length = 2;
    acquisition::Core core;
    TEST_ASSERT_TRUE(core.initialize(config));
    TEST_ASSERT_FALSE(core.adc_sample(pin, 0));
    TEST_ASSERT_FALSE(core.adc_sample(pin, 4096));
    TEST_ASSERT_FALSE(core.snapshot().valid & (uint32_t{1} << pin));
    TEST_ASSERT_TRUE(core.adc_sample(pin, 0));
    TEST_ASSERT_TRUE(core.snapshot().valid & (uint32_t{1} << pin));
    TEST_ASSERT_EQUAL_UINT16(0, core.snapshot().values[pin]);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_skip_slots_and_wrap);
    RUN_TEST(test_independent_inputs_and_partial_blocks);
    RUN_TEST(test_first_zero_requires_a_complete_block);
    RUN_TEST(test_invalid_configuration_rejected);
    return UNITY_END();
}

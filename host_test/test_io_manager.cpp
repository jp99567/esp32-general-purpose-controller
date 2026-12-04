#include "unity.h"
#include "io_manager.hpp"

namespace {
int depth, digital_writes, pwm_writes, result;
acquisition::Snapshot latest;
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
}
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *storage) { return storage; }
int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { ++depth; return pdTRUE; }
int xSemaphoreGive(SemaphoreHandle_t) { --depth; return pdTRUE; }
esp_err_t io_driver::Digital::write(std::size_t, uint32_t) { if (depth != 1) return 88; ++digital_writes; return result; }
esp_err_t io_driver::Pwm::write(std::size_t, uint32_t) { if (depth != 1) return 88; ++pwm_writes; return result; }
acquisition::Snapshot acquisition::Acquisition::snapshot() { return latest; }
extern "C" void setUp(void) { depth = digital_writes = pwm_writes = result = 0; latest = {}; }
extern "C" void tearDown(void) {}

static void test_output_validation_serialization_and_flush()
{
    app_config::Configuration config;
    auto &d = config.pins[index("D19")]; d.used = true; d.function = board::Function::DigitalOutput;
    auto &p = config.pins[index("D25")]; p.used = true; p.function = board::Function::Pwm;
    auto &a = config.pins[index("D34")]; a.used = true; a.function = board::Function::Adc;
    latest.inputs = uint32_t{1} << index("D34");
    latest.values[index("D34")] = 123;
    io_driver::Digital digital;
    io_driver::Pwm pwm;
    io_driver::Adc adc;
    acquisition::Acquisition inputs(digital, adc);
    acquisition::IoManager manager(digital, pwm, inputs);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, manager.write(index("D19"), 1));
    TEST_ASSERT_EQUAL_INT(ESP_OK, manager.initialize(config));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, manager.initialize(config));
    TEST_ASSERT_EQUAL_INT(ESP_OK, manager.write(index("D19"), 1));
    TEST_ASSERT_EQUAL_INT(ESP_OK, manager.write(index("D19"), 1));
    TEST_ASSERT_EQUAL_INT(ESP_OK, manager.write(index("D25"), 1023));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, manager.write(index("D19"), 2));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, manager.write(index("D25"), 1024));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, manager.write(index("D34"), 0));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, manager.write(app_config::kPinCount, 0));
    TEST_ASSERT_EQUAL_INT(2, digital_writes);
    TEST_ASSERT_EQUAL_INT(1, pwm_writes);
    result = 77;
    TEST_ASSERT_EQUAL_INT(77, manager.write(index("D25"), 0));
    TEST_ASSERT_EQUAL_INT(0, depth);
    const auto flushed = manager.flush();
    TEST_ASSERT_EQUAL_UINT32(uint32_t{1} << index("D34"), flushed.inputs);
    TEST_ASSERT_EQUAL_UINT16(123, flushed.values[index("D34")]);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_output_validation_serialization_and_flush);
    return UNITY_END();
}

#include "unity.h"
#include "acquisition.hpp"

namespace {
TaskFunction_t entry;
void *argument;
uint32_t tick;
int delays, adc_reads, gpio_reads, end_delay;
bool missed;
struct End {};
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
}
int xTaskCreate(TaskFunction_t f, const char *, uint32_t, void *arg, unsigned, TaskHandle_t *out)
{
    entry = f; argument = arg; *out = arg; return pdPASS;
}
TickType_t xTaskGetTickCount() { return tick; }
int xTaskDelayUntil(TickType_t *anchor, TickType_t period)
{
    if (++delays == end_delay) throw End{};
    *anchor += period;
    if (missed && delays == 1) { tick = 4; return 0; }
    tick = *anchor;
    return pdTRUE;
}
esp_err_t io_driver::Adc::read(std::size_t, uint16_t &out) const
{
    ++adc_reads;
    out = (adc_reads == 2 || adc_reads == 4) ? 0 : 100;
    return (adc_reads == 2 || adc_reads == 4) ? 77 : ESP_OK;
}
esp_err_t io_driver::Digital::read(std::size_t, bool &out) const { ++gpio_reads; out = true; return ESP_OK; }
extern "C" void setUp(void) { tick = 0; delays = adc_reads = gpio_reads = 0; end_delay = 4; missed = false; entry = nullptr; argument = nullptr; }
extern "C" void tearDown(void) {}

static void test_failed_read_does_not_enter_filter()
{
    app_config::Configuration config;
    auto &a = config.pins[index("D34")]; a.used = true; a.function = board::Function::Adc; a.median_length = 1; a.average_length = 2;
    auto &d = config.pins[index("D18")]; d.used = true; d.function = board::Function::DigitalInput; d.debounce_scans = 2;
    io_driver::Digital digital;
    io_driver::Adc adc;
    acquisition::Acquisition acq(digital, adc);
    TEST_ASSERT_EQUAL_INT(ESP_OK, acq.initialize(config));
    TEST_ASSERT_EQUAL_UINT32(uint32_t{1} << index("D18"), acq.snapshot().valid);
    TEST_ASSERT_EQUAL_INT(ESP_OK, acq.start());
    end_delay = 5;
    try { entry(argument); } catch (const End &) {}
    const auto snapshot = acq.snapshot();
    TEST_ASSERT_EQUAL_INT(4, adc_reads);
    TEST_ASSERT_EQUAL_INT(4, gpio_reads);
    TEST_ASSERT_EQUAL_UINT64(2, snapshot.read_errors);
    TEST_ASSERT_EQUAL_UINT16(100, snapshot.values[index("D34")]);
    TEST_ASSERT_EQUAL_UINT16(1, snapshot.values[index("D18")]);
    TEST_ASSERT_EQUAL_UINT32(snapshot.inputs, snapshot.valid);
}

static void test_late_wait_skips_without_sampling()
{
    app_config::Configuration config;
    auto &a = config.pins[index("D34")]; a.used = true; a.function = board::Function::Adc; a.median_length = 1; a.average_length = 1;
    io_driver::Digital digital;
    io_driver::Adc adc;
    acquisition::Acquisition acq(digital, adc);
    TEST_ASSERT_EQUAL_INT(ESP_OK, acq.initialize(config));
    TEST_ASSERT_EQUAL_INT(ESP_OK, acq.start());
    missed = true;
    try { entry(argument); } catch (const End &) {}
    TEST_ASSERT_EQUAL_INT(2, adc_reads);
    TEST_ASSERT_EQUAL_UINT64(4, acq.snapshot().overruns);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_failed_read_does_not_enter_filter);
    RUN_TEST(test_late_wait_skips_without_sampling);
    return UNITY_END();
}

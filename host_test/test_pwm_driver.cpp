#include "unity.h"
#include "pwm.hpp"
#include "driver/ledc.h"

#include <vector>

namespace {
std::vector<ledc_channel_config_t> channels;
ledc_timer_config_t timer;
int timers, updates, sets, lock_depth, fail_at, operations;
uint32_t last_duty;
int last_channel;
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
void add(app_config::Configuration &c, const char *label, uint32_t duty)
{
    auto &p = c.pins[index(label)];
    p.used = true;
    p.function = board::Function::Pwm;
    p.initial_value = duty;
}
esp_err_t result() { return ++operations == fail_at ? 77 : ESP_OK; }
}
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *s) { return s; }
int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { ++lock_depth; return pdTRUE; }
int xSemaphoreGive(SemaphoreHandle_t) { --lock_depth; return pdTRUE; }
esp_err_t ledc_timer_config(const ledc_timer_config_t *c) { timer = *c; ++timers; return result(); }
esp_err_t ledc_channel_config(const ledc_channel_config_t *c) { channels.push_back(*c); return result(); }
esp_err_t ledc_set_duty(ledc_mode_t, ledc_channel_t c, uint32_t duty)
{
    if (lock_depth != 1) return 88;
    ++sets; last_channel = c; last_duty = duty; return result();
}
esp_err_t ledc_update_duty(ledc_mode_t, ledc_channel_t c)
{
    if (lock_depth != 1 || c != last_channel) return 88;
    ++updates; return result();
}
extern "C" void setUp(void) { channels.clear(); timers = updates = sets = lock_depth = fail_at = operations = 0; timer = {}; }
extern "C" void tearDown(void) {}

static void test_shared_timer_order_initial_duties_and_updates(void)
{
    app_config::Configuration config;
    config.pwm.frequency_hz = 2000;
    config.pwm.resolution_bits = 12;
    add(config, "D25", 4095);
    add(config, "D4", 3);
    add(config, "D26", 512);
    io_driver::Pwm pwm;
    TEST_ASSERT_EQUAL_INT(ESP_OK, pwm.initialize(config));
    TEST_ASSERT_EQUAL_INT(1, timers);
    TEST_ASSERT_EQUAL_INT(LEDC_LOW_SPEED_MODE, timer.speed_mode);
    TEST_ASSERT_EQUAL_INT(LEDC_USE_APB_CLK, timer.clk_cfg);
    TEST_ASSERT_EQUAL_INT(LEDC_TIMER_0, timer.timer_num);
    TEST_ASSERT_EQUAL_INT(12, timer.duty_resolution);
    TEST_ASSERT_EQUAL_UINT32(2000, timer.freq_hz);
    TEST_ASSERT_EQUAL_UINT32(3, channels.size());
    TEST_ASSERT_EQUAL_INT(4, channels[0].gpio_num);
    TEST_ASSERT_EQUAL_INT(26, channels[1].gpio_num);
    TEST_ASSERT_EQUAL_INT(25, channels[2].gpio_num);
    for (int i = 0; i < 3; ++i) {
        TEST_ASSERT_EQUAL_INT(i, channels[i].channel);
        TEST_ASSERT_EQUAL_INT(LEDC_TIMER_0, channels[i].timer_sel);
        TEST_ASSERT_EQUAL_INT(LEDC_LOW_SPEED_MODE, channels[i].speed_mode);
    }
    TEST_ASSERT_EQUAL_UINT32(3, channels[0].duty);
    TEST_ASSERT_EQUAL_UINT32(512, channels[1].duty);
    TEST_ASSERT_EQUAL_UINT32(4095, channels[2].duty);
    TEST_ASSERT_EQUAL_INT(ESP_OK, pwm.write(index("D25"), 4095));
    TEST_ASSERT_EQUAL_INT(2, last_channel);
    TEST_ASSERT_EQUAL_UINT32(4095, last_duty);
    TEST_ASSERT_EQUAL_INT(1, updates);
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, pwm.write(index("D25"), 4096));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, pwm.write(index("D18"), 0));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, pwm.write(app_config::kPinCount, 0));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, pwm.initialize(config));
}

static void test_invalid_capacity_and_error_propagation(void)
{
    app_config::Configuration config;
    const char *pins[] = {"D4", "RX2", "TX2", "D18", "D19", "D21", "D22", "D23", "D13"};
    for (int i = 0; i < 8; ++i) add(config, pins[i], 0);
    io_driver::Pwm eight;
    TEST_ASSERT_EQUAL_INT(ESP_OK, eight.initialize(config));
    TEST_ASSERT_EQUAL_UINT32(8, channels.size());
    add(config, pins[8], 0);
    io_driver::Pwm nine;
    operations = timers = 0;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, nine.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, operations);
    config = {};
    add(config, "D25", 1024);
    io_driver::Pwm bad_duty;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, bad_duty.initialize(config));
    config.pins[index("D25")].initial_value = 0;
    for (int failure = 1; failure <= 2; ++failure) {
        operations = 0; fail_at = failure;
        io_driver::Pwm pwm;
        TEST_ASSERT_EQUAL_INT(77, pwm.initialize(config));
        TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, pwm.write(index("D25"), 0));
    }
    operations = fail_at = 0;
    io_driver::Pwm pwm;
    TEST_ASSERT_EQUAL_INT(ESP_OK, pwm.initialize(config));
    fail_at = operations + 1;
    TEST_ASSERT_EQUAL_INT(77, pwm.write(index("D25"), 1));
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
    fail_at = operations + 2;
    TEST_ASSERT_EQUAL_INT(77, pwm.write(index("D25"), 1));
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
}

static void test_empty_and_invalid_configuration(void)
{
    app_config::Configuration config;
    io_driver::Pwm empty;
    TEST_ASSERT_EQUAL_INT(ESP_OK, empty.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, timers);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, empty.write(index("D25"), 0));

    config.pwm.frequency_hz = 40000001;
    config.pwm.resolution_bits = 1;
    io_driver::Pwm invalid_pair;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid_pair.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, operations);

    config = {};
    add(config, "D34", 0);
    io_driver::Pwm invalid_pin;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid_pin.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, operations);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_shared_timer_order_initial_duties_and_updates);
    RUN_TEST(test_invalid_capacity_and_error_propagation);
    RUN_TEST(test_empty_and_invalid_configuration);
    return UNITY_END();
}

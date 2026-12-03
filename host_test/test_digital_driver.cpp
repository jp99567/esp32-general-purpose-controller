#include "unity.h"
#include "digital.hpp"
#include "driver/gpio.h"

#include <vector>

namespace {
struct Call { char kind; int gpio; uint32_t level; gpio_config_t config; };
std::vector<Call> calls;
int fail_call;
int raw_level;
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
void add(app_config::Configuration &config, const char *label, board::Function function, board::Pull pull = board::Pull::None, uint32_t initial = 0)
{
    auto &pin = config.pins[index(label)];
    pin.used = true;
    pin.function = function;
    pin.pull = pull;
    pin.initial_value = initial;
}
}

esp_err_t gpio_config(const gpio_config_t *c)
{
    calls.push_back({'c', 0, 0, *c});
    return static_cast<int>(calls.size()) == fail_call ? 77 : ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t gpio, uint32_t level)
{
    calls.push_back({'w', gpio, level, {}});
    return static_cast<int>(calls.size()) == fail_call ? 77 : ESP_OK;
}
int gpio_get_level(gpio_num_t gpio) { calls.push_back({'r', gpio, 0, {}}); return raw_level; }
extern "C" void setUp(void) { calls.clear(); fail_call = 0; raw_level = 0; }
extern "C" void tearDown(void) {}

static void test_configuration_and_io(void)
{
    app_config::Configuration config;
    add(config, "D4", board::Function::DigitalInput, board::Pull::Up);
    add(config, "RX2", board::Function::DigitalInput, board::Pull::Down);
    add(config, "TX2", board::Function::DigitalInput);
    add(config, "D18", board::Function::DigitalOutput, board::Pull::None, 0);
    add(config, "D19", board::Function::DigitalOutput, board::Pull::None, 1);
    io_driver::Digital driver;
    TEST_ASSERT_EQUAL_INT(ESP_OK, driver.initialize(config));
    TEST_ASSERT_EQUAL_UINT32(7, calls.size());
    TEST_ASSERT_EQUAL_UINT64(uint64_t{1} << 4, calls[0].config.pin_bit_mask);
    TEST_ASSERT_EQUAL_INT(GPIO_MODE_INPUT, calls[0].config.mode);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLUP_ENABLE, calls[0].config.pull_up_en);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLDOWN_DISABLE, calls[0].config.pull_down_en);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLDOWN_ENABLE, calls[1].config.pull_down_en);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLUP_DISABLE, calls[2].config.pull_up_en);
    TEST_ASSERT_EQUAL_INT(GPIO_PULLDOWN_DISABLE, calls[2].config.pull_down_en);
    TEST_ASSERT_EQUAL_CHAR('w', calls[3].kind);
    TEST_ASSERT_EQUAL_INT(18, calls[3].gpio);
    TEST_ASSERT_EQUAL_UINT32(0, calls[3].level);
    TEST_ASSERT_EQUAL_INT(GPIO_MODE_OUTPUT, calls[4].config.mode);
    TEST_ASSERT_EQUAL_CHAR('w', calls[5].kind);
    TEST_ASSERT_EQUAL_INT(19, calls[5].gpio);
    TEST_ASSERT_EQUAL_UINT32(1, calls[5].level);
    TEST_ASSERT_EQUAL_UINT64(uint64_t{1} << 19, calls[6].config.pin_bit_mask);
    bool level = false;
    raw_level = 1;
    TEST_ASSERT_EQUAL_INT(ESP_OK, driver.read(index("D4"), level));
    TEST_ASSERT_TRUE(level);
    TEST_ASSERT_EQUAL_INT(ESP_OK, driver.write(index("D19"), 0));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, driver.write(index("D4"), 0));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, driver.write(index("D19"), 2));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, driver.read(index("D19"), level));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, driver.read(app_config::kPinCount, level));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, driver.initialize(config));
}

static void test_invalid_configuration_and_driver_failures(void)
{
    app_config::Configuration config;
    add(config, "D2", board::Function::DigitalOutput);
    io_driver::Digital invalid;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid.initialize(config));
    TEST_ASSERT_TRUE(calls.empty());
    config = {};
    add(config, "D34", board::Function::DigitalInput, board::Pull::Up);
    io_driver::Digital invalid_pull;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid_pull.initialize(config));
    TEST_ASSERT_TRUE(calls.empty());
    config = {};
    add(config, "D18", board::Function::DigitalOutput, board::Pull::None, 1);
    for (int failure = 1; failure <= 2; ++failure) {
        calls.clear();
        fail_call = failure;
        io_driver::Digital driver;
        TEST_ASSERT_EQUAL_INT(77, driver.initialize(config));
        TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, driver.write(index("D18"), 0));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_configuration_and_io);
    RUN_TEST(test_invalid_configuration_and_driver_failures);
    return UNITY_END();
}

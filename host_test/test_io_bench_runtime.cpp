#include "unity.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/semphr.h"

#include <cstring>

extern "C" void app_main();
namespace bench {
void run_acquisition() {}
void run_storage(char) {}
void run_validation() {}
}

namespace {
const char *script;
const char *scenario;
int gpio_configs, gpio_reads, timers, channels, sets, updates, duty, lock_depth;
bool fail_timer, fail_gpio, before_selection;
int adc_configs, adc_reads;
bool fail_adc;
}

struct adc_oneshot_unit_ctx_t {};
adc_oneshot_unit_ctx_t adc_unit;
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *, adc_oneshot_unit_handle_t *out)
{
    if (fail_adc) return 77;
    *out = &adc_unit;
    return ESP_OK;
}
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t, adc_channel_t, const adc_oneshot_chan_cfg_t *) { ++adc_configs; return ESP_OK; }
esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t, adc_channel_t, int *out) { ++adc_reads; *out = 456; return ESP_OK; }
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t) { return ESP_OK; }

const char *esp_err_to_name(esp_err_t err) { return err == ESP_ERR_INVALID_ARG ? "ESP_ERR_INVALID_ARG" : "ERROR"; }
esp_err_t uart_driver_install(uart_port_t, int, int, int, void *, int) { return ESP_OK; }
int uart_read_bytes(uart_port_t, void *data, uint32_t, uint32_t)
{
    if (!*script) return -1;
    *static_cast<char *>(data) = *script++;
    return 1;
}
esp_err_t gpio_config(const gpio_config_t *)
{
    if (script[-1] == '?') before_selection = true;
    ++gpio_configs;
    return fail_gpio ? 77 : ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t, uint32_t) { return ESP_OK; }
int gpio_get_level(gpio_num_t) { ++gpio_reads; return 1; }
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *s) { return s; }
int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { ++lock_depth; return pdTRUE; }
int xSemaphoreGive(SemaphoreHandle_t) { --lock_depth; return pdTRUE; }
esp_err_t ledc_timer_config(const ledc_timer_config_t *)
{
    if (script[-1] == '?') before_selection = true;
    ++timers;
    return fail_timer ? 77 : ESP_OK;
}
esp_err_t ledc_channel_config(const ledc_channel_config_t *) { ++channels; return ESP_OK; }
esp_err_t ledc_set_duty(ledc_mode_t, ledc_channel_t, uint32_t value)
{
    if (lock_depth != 1) return 77;
    ++sets; duty = static_cast<int>(value); return ESP_OK;
}
esp_err_t ledc_update_duty(ledc_mode_t, ledc_channel_t)
{
    if (lock_depth != 1) return 77;
    ++updates; return ESP_OK;
}
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_fixture_flow(void)
{
    if (std::strcmp(scenario, "input") == 0) script = "?br";
    else if (std::strcmp(scenario, "gpioerror") == 0) { script = "?br"; fail_gpio = true; }
    else if (std::strcmp(scenario, "default") == 0) script = "?gux";
    else if (std::strcmp(scenario, "nondefault") == 0) script = "?hux";
    else if (std::strcmp(scenario, "adc") == 0) script = "?jr";
    else if (std::strcmp(scenario, "divider") == 0) script = "?lr";
    else if (std::strcmp(scenario, "adcerror") == 0) { script = "?jr"; fail_adc = true; }
    else { script = "?gux"; fail_timer = true; }
    app_main();
    TEST_ASSERT_FALSE(before_selection);
    if (std::strcmp(scenario, "adc") == 0 || std::strcmp(scenario, "divider") == 0 || fail_adc) {
        const int expected = fail_adc ? 0 : std::strcmp(scenario, "divider") == 0 ? 1 : 3;
        TEST_ASSERT_EQUAL_INT(expected, adc_configs);
        TEST_ASSERT_EQUAL_INT(expected, adc_reads);
        if (fail_adc) TEST_ASSERT_EQUAL_CHAR('r', *script);
    } else if (std::strcmp(scenario, "input") == 0 || fail_gpio) {
        TEST_ASSERT_EQUAL_INT(1, gpio_configs);
        TEST_ASSERT_EQUAL_INT(fail_gpio ? 0 : 1, gpio_reads);
        TEST_ASSERT_EQUAL_INT(0, timers);
        if (fail_gpio) TEST_ASSERT_EQUAL_CHAR('r', *script);
    } else {
        TEST_ASSERT_EQUAL_INT(1, timers);
        if (fail_timer) {
            TEST_ASSERT_EQUAL_INT(0, channels);
            TEST_ASSERT_EQUAL_INT(0, sets);
            TEST_ASSERT_EQUAL_CHAR('u', *script);
        } else {
            TEST_ASSERT_EQUAL_INT(2, channels);
            TEST_ASSERT_EQUAL_INT(1, sets);
            TEST_ASSERT_EQUAL_INT(1, updates);
            TEST_ASSERT_EQUAL_INT(std::strcmp(scenario, "default") == 0 ? 768 : 3072, duty);
            TEST_ASSERT_EQUAL_INT(0, lock_depth);
        }
    }
}

int main(int argc, char **argv)
{
    scenario = argc > 1 ? argv[1] : "input";
    UNITY_BEGIN();
    RUN_TEST(test_fixture_flow);
    return UNITY_END();
}

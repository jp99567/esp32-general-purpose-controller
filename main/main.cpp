#include "esp_console.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "adc.hpp"
#include "acquisition.hpp"
#include "config_store.hpp"
#include "digital.hpp"
#include "io_manager.hpp"
#include "nvs_storage.hpp"
#include "pwm.hpp"

static const char *TAG = "APP";
static_assert(CONFIG_ESP_MAIN_TASK_STACK_SIZE >= 16384, "Configuration loading requires at least a 16 KiB main task stack");

namespace {
io_driver::Digital digital;
io_driver::Pwm pwm;
io_driver::Adc adc;
acquisition::Acquisition inputs(digital, adc);
acquisition::IoManager io(digital, pwm, inputs);
config_store::NvsStorage storage;
config_store::ConfigStore store(storage);

bool check(const char *operation, esp_err_t err)
{
    if (err == ESP_OK) return true;
    ESP_LOGE(TAG, "%s failed: %s", operation, esp_err_to_name(err));
    return false;
}
}

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "wroom_io_controller starting (ESP-IDF %s)", esp_get_idf_version());
    const esp_err_t nvs_error = config_store::init_nvs_preserving();

    // Standard ESP-IDF console REPL on the default console (UART0, see sdkconfig).
    esp_console_repl_t *repl = nullptr;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();

    esp_err_t err = esp_console_new_repl_stdio(&repl_config, &repl);
    if (err == ESP_OK) {
        err = esp_console_register_help_command();
    }
    if (err == ESP_OK) {
        err = esp_console_start_repl(repl);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "console start failed: %s", esp_err_to_name(err));
    }
    if (nvs_error != ESP_OK) {
        ESP_LOGE(TAG, "NVS initialization failed: %s; stored data preserved", esp_err_to_name(nvs_error));
    }

    const size_t heap_before = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    const auto loaded = nvs_error == ESP_OK ? store.load() :
        config_store::LoadResult{app_config::empty_configuration(), false, "NVS initialization failed"};
    if (!loaded.from_store) ESP_LOGW("CFG", "using empty configuration: %s", loaded.reason.c_str());
    const auto &config = loaded.config;
    if (!check("digital initialization", digital.initialize(config)) ||
        !check("PWM initialization", pwm.initialize(config)) ||
        !check("ADC initialization", adc.initialize(config)) ||
        !check("acquisition initialization", inputs.initialize(config)) ||
        !check("I/O manager initialization", io.initialize(config)) ||
        !check("acquisition start", inputs.start())) return;
    ESP_LOGI(TAG, "local I/O initialized (%s configuration); heap before=%u after=%u; main stack free minimum=%u bytes",
             loaded.from_store ? "stored" : "empty", static_cast<unsigned>(heap_before),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));

    uint64_t reported = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        const auto snapshot = inputs.snapshot();
        if (snapshot.read_errors != reported) {
            ESP_LOGW("ADC", "input read failures since last report: %llu",
                     static_cast<unsigned long long>(snapshot.read_errors - reported));
            reported = snapshot.read_errors;
        }
    }
}

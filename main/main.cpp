#include "esp_console.h"
#include "esp_idf_version.h"
#include "esp_log.h"

static const char *TAG = "APP";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "wroom_io_controller starting (ESP-IDF %s)", esp_get_idf_version());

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
}

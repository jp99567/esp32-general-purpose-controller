#include "esp_idf_version.h"
#include "esp_log.h"

static const char *TAG = "APP";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "wroom_io_controller starting (ESP-IDF %s)", esp_get_idf_version());
}

#include "unity.h"
#include "../main/wifi_lifecycle.hpp"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include <cstring>

namespace {
wifi_config_t config{};
esp_netif_t netif;
int starts = 0, stops = 0, writes = 0;
esp_err_t write_result = ESP_OK;
}
const char *WIFI_EVENT = "wifi";
const char *IP_EVENT = "ip";
const char *esp_err_to_name(esp_err_t) { return "test error"; }
void fake_log(const char *, const char *, ...) {}
esp_err_t esp_netif_init() { return ESP_OK; }
esp_err_t esp_event_loop_create_default() { return ESP_OK; }
esp_netif_t *esp_netif_new(const esp_netif_config_t *) { return &netif; }
void esp_netif_destroy(esp_netif_t *) {}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t *) { return ESP_OK; }
esp_err_t esp_wifi_set_default_wifi_sta_handlers() { return ESP_OK; }
esp_err_t esp_wifi_clear_default_wifi_driver_and_handlers(esp_netif_t *) { return ESP_OK; }
esp_err_t esp_wifi_init(const wifi_init_config_t *) { return ESP_OK; }
esp_err_t esp_wifi_deinit() { return ESP_OK; }
esp_err_t esp_wifi_set_storage(int) { return ESP_OK; }
esp_err_t esp_wifi_set_mode(int) { return ESP_OK; }
esp_err_t esp_wifi_start() { ++starts; return ESP_OK; }
esp_err_t esp_wifi_stop() { ++stops; return ESP_OK; }
esp_err_t esp_wifi_connect() { return ESP_OK; }
esp_err_t esp_wifi_restore() { return ESP_OK; }
esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t *out) { *out = config; return ESP_OK; }
esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t *value)
{
    ++writes;
    if (write_result == ESP_OK) config = *value;
    return write_result;
}
esp_err_t esp_event_handler_register(esp_event_base_t, int32_t, esp_event_handler_t, void *) { return ESP_OK; }
esp_err_t esp_event_handler_unregister(esp_event_base_t, int32_t, esp_event_handler_t) { return ESP_OK; }
SemaphoreHandle_t xSemaphoreCreateMutex() { return &config; }
int xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
int xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
void vSemaphoreDelete(SemaphoreHandle_t) {}
int xTaskCreate(TaskFunction_t, const char *, uint32_t, void *, unsigned, TaskHandle_t *out) { *out = &config; return pdPASS; }
TickType_t xTaskGetTickCount() { return 0; }
uint32_t ulTaskNotifyTake(int, TickType_t) { return 0; }
void xTaskNotifyGive(TaskHandle_t) {}
void vTaskDelete(TaskHandle_t) {}
extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_unconfigured()
{
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_lifecycle::start());
    TEST_ASSERT_EQUAL_INT(0, starts);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, wifi_lifecycle::set_credentials("ssid", "short"));
    TEST_ASSERT_EQUAL_INT(0, writes);
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_lifecycle::set_credentials("ssid", "password"));
    TEST_ASSERT_EQUAL_INT(0, stops);
    TEST_ASSERT_EQUAL_INT(1, writes);
}

static void test_configured()
{
    config.sta.ssid[0] = 'x';
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_lifecycle::start());
    TEST_ASSERT_EQUAL_INT(1, starts);
    write_result = ESP_FAIL;
    TEST_ASSERT_EQUAL_INT(ESP_FAIL, wifi_lifecycle::set_credentials("ssid", "password"));
    TEST_ASSERT_EQUAL_INT(1, stops);
    TEST_ASSERT_EQUAL_INT(2, starts);
    write_result = ESP_OK;
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_lifecycle::set_credentials("ssid", "password"));
    TEST_ASSERT_EQUAL_INT(2, stops);
    TEST_ASSERT_EQUAL_INT(2, writes);
}

int main(int argc, char **argv)
{
    UNITY_BEGIN();
    if (argc > 1 && std::strcmp(argv[1], "configured") == 0) RUN_TEST(test_configured);
    else RUN_TEST(test_unconfigured);
    return UNITY_END();
}

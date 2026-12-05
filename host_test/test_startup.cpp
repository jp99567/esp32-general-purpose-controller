#include "unity.h"
#include "acquisition.hpp"
#include "io_manager.hpp"
#include "nvs_storage.hpp"
#include "esp_console.h"
#include "../main/wifi_lifecycle.hpp"
#include "../main/local_console.hpp"
#include "../main/mqtt_transport.hpp"

#include <cstring>
#include <string>

extern "C" void app_main();
namespace {
const char *scenario;
std::string calls;
bool enabled_pin;
struct End {};
void call(const char *text) { calls += text; calls += ' '; }
}
void fake_log(const char *, const char *, ...) {}
const char *esp_get_idf_version() { return "test"; }
const char *esp_err_to_name(esp_err_t) { return "error"; }
esp_err_t local_console::start() { call("console"); return ESP_OK; }
const mqtt_settings::Settings *local_console::mqtt_settings_at_startup() { return nullptr; }
esp_err_t mqtt_transport::start(const app_config::Configuration &, acquisition::IoManager &, const mqtt_settings::Settings &, config_store::ConfigStore *) { call("mqtt"); return ESP_OK; }
void vTaskDelay(TickType_t) { throw End{}; }
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t) { return 1000; }
std::size_t heap_caps_get_free_size(uint32_t) { return 1000; }
app_config::Configuration app_config::empty_configuration() { return {}; }
config_store::NvsStorage::~NvsStorage() {}
config_store::Storage::ReadResult config_store::NvsStorage::read(std::string &, std::size_t) { return {}; }
int config_store::NvsStorage::write(std::string_view) { return 0; }
int config_store::NvsStorage::commit() { return 0; }
esp_err_t config_store::init_nvs_preserving() { call("nvs"); return std::strcmp(scenario, "nvs_error") == 0 ? 77 : ESP_OK; }
esp_err_t wifi_lifecycle::start() { call("wifi"); return std::strcmp(scenario, "wifi_error") == 0 ? 77 : ESP_OK; }
config_store::LoadResult config_store::ConfigStore::load()
{
    call("load");
    LoadResult r;
    r.from_store = std::strcmp(scenario, "invalid") != 0;
    if (r.from_store) r.config.pins[0].used = true;
    else r.reason = "invalid";
    return r;
}
esp_err_t io_driver::Digital::initialize(const app_config::Configuration &c) { call("digital"); enabled_pin = c.pins[0].used; return ESP_OK; }
esp_err_t io_driver::Pwm::initialize(const app_config::Configuration &) { call("pwm"); return std::strcmp(scenario, "driver_error") == 0 ? 77 : ESP_OK; }
esp_err_t io_driver::Adc::initialize(const app_config::Configuration &) { call("adc"); return ESP_OK; }
esp_err_t acquisition::Acquisition::initialize(const app_config::Configuration &) { call("acq"); return ESP_OK; }
esp_err_t acquisition::IoManager::initialize(const app_config::Configuration &) { call("manager"); return ESP_OK; }
esp_err_t acquisition::Acquisition::start() { call("start"); return ESP_OK; }
acquisition::Snapshot acquisition::Acquisition::snapshot() { return {}; }
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_startup()
{
    try { app_main(); } catch (const End &) {}
    if (std::strcmp(scenario, "driver_error") == 0) {
        TEST_ASSERT_EQUAL_STRING("nvs console load digital pwm ", calls.c_str());
    } else if (std::strcmp(scenario, "nvs_error") == 0) {
        TEST_ASSERT_EQUAL_STRING("nvs console digital pwm adc acq manager start wifi ", calls.c_str());
        TEST_ASSERT_FALSE(enabled_pin);
    } else {
        TEST_ASSERT_EQUAL_STRING("nvs console load digital pwm adc acq manager start wifi ", calls.c_str());
        TEST_ASSERT_EQUAL_INT(std::strcmp(scenario, "invalid") != 0, enabled_pin);
    }
}
int main(int argc, char **argv)
{
    scenario = argc > 1 ? argv[1] : "valid";
    UNITY_BEGIN();
    RUN_TEST(test_startup);
    return UNITY_END();
}

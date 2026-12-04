#include "unity.h"
#include "diagnostics.hpp"
#include "acquisition.hpp"
#include "io_manager.hpp"
#include "nvs_storage.hpp"
#include "driver/uart.h"

#include <cstring>
#include <string>

namespace {
const char *scenario, *script;
int writes, commits, injections, outputs;
std::string stored;
}
const char *esp_err_to_name(esp_err_t) { return "error"; }
int uart_read_bytes(uart_port_t, void *data, uint32_t, uint32_t)
{
    if (!*script) return -1;
    *static_cast<char *>(data) = *script++;
    return 1;
}
std::size_t heap_caps_get_free_size(uint32_t) { return 1000; }
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t) { return 500; }
esp_err_t io_driver::Digital::initialize(const app_config::Configuration &) { return ESP_OK; }
esp_err_t io_driver::Pwm::initialize(const app_config::Configuration &) { return ESP_OK; }
esp_err_t io_driver::Adc::initialize(const app_config::Configuration &) { return ESP_OK; }
esp_err_t acquisition::Acquisition::initialize(const app_config::Configuration &) { return ESP_OK; }
esp_err_t acquisition::Acquisition::start() { return ESP_OK; }
acquisition::Snapshot acquisition::Acquisition::snapshot() { return {}; }
void acquisition::Acquisition::inject_delay_once(TickType_t ticks) { if (ticks == 35) ++injections; }
esp_err_t acquisition::IoManager::initialize(const app_config::Configuration &) { return ESP_OK; }
esp_err_t acquisition::IoManager::write(std::size_t, uint32_t) { ++outputs; return ESP_OK; }
config_store::NvsStorage::~NvsStorage() {}
config_store::Storage::ReadResult config_store::NvsStorage::read(std::string &out, std::size_t) { out = stored; return {ReadStatus::Ok, 0}; }
int config_store::NvsStorage::write(std::string_view text) { ++writes; stored = text; return 0; }
int config_store::NvsStorage::commit() { ++commits; return 0; }
esp_err_t config_store::init_nvs_preserving() { return ESP_OK; }
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

static void test_diagnostics()
{
    if (std::strcmp(scenario, "cancel") == 0) {
        script = "n"; bench::run_storage('v');
        TEST_ASSERT_EQUAL_INT(0, writes);
        TEST_ASSERT_EQUAL_INT(0, commits);
    } else if (std::strcmp(scenario, "valid") == 0) {
        script = "y"; bench::run_storage('v');
        TEST_ASSERT_EQUAL_INT(1, writes);
        TEST_ASSERT_EQUAL_INT(1, commits);
        TEST_ASSERT_TRUE(app_config::parse(stored).ok);
    } else if (std::strcmp(scenario, "invalid") == 0) {
        script = "y"; bench::run_storage('w');
        TEST_ASSERT_EQUAL_INT(1, writes);
        TEST_ASSERT_FALSE(app_config::parse(stored).ok);
    } else if (std::strcmp(scenario, "preserved") == 0) {
        stored = R"({"version":1,"scan_interval_ms":0,"pins":{}})";
        script = ""; bench::run_storage('q');
        TEST_ASSERT_EQUAL_INT(0, writes);
    } else if (std::strcmp(scenario, "validation") == 0) {
        script = ""; bench::run_validation();
    } else {
        script = "fmo11"; bench::run_acquisition();
        TEST_ASSERT_EQUAL_INT(1, injections);
        TEST_ASSERT_EQUAL_INT(2, outputs);
    }
}
int main(int argc, char **argv)
{
    scenario = argc > 1 ? argv[1] : "acquisition";
    UNITY_BEGIN();
    RUN_TEST(test_diagnostics);
    return UNITY_END();
}

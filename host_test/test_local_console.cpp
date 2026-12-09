#include "unity.h"
#include "../main/local_console.hpp"
#include "../main/mqtt_settings.hpp"
#include "../main/mqtt_transport.hpp"
#include "nvs_storage.hpp"
#include "esp_console.h"
#include "driver/uart.h"
#include "freertos/task.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <map>
#include <string>
#include <vector>
#include <unistd.h>

namespace {
struct End {};
struct Restart {};
TaskFunction_t task_fn;
std::map<std::string, esp_console_cmd_func_t> commands;
std::string stored, pending, input;
size_t offset;
std::vector<uart_event_t> events;
size_t event_offset;
int writes;
int resets;
int restarts;
esp_err_t reset_result;
esp_err_t set_result;
int wifi_sets;
std::string saved_ssid, saved_password;
std::string logs;
}

void fake_log(const char *, const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    logs += buffer;
    logs += '\n';
}
const char *wifi_status() { return "test"; }
void mqtt_transport::shutdown() {}
bool mqtt_transport::flush_all() { return false; }
namespace wifi_lifecycle {
const char *status() { return wifi_status(); }
esp_err_t reset_credentials() { ++resets; return reset_result; }
esp_err_t set_credentials(const char *ssid, const char *password) {
    ++wifi_sets;
    saved_ssid = ssid;
    saved_password = password;
    return set_result;
}
}
const char *esp_err_to_name(esp_err_t) { return "TEST_ERROR"; }
config_store::NvsStorage::~NvsStorage() {}
config_store::Storage::ReadResult config_store::NvsStorage::read(std::string &out, size_t max)
{
    if (stored.empty()) return {ReadStatus::NotFound, 0};
    if (stored.size() > max) return {ReadStatus::TooLarge, 0};
    out = stored;
    return {ReadStatus::Ok, 0};
}
int config_store::NvsStorage::write(std::string_view bytes) { ++writes; pending.assign(bytes); return 0; }
int config_store::NvsStorage::commit() { stored = pending; return 0; }
esp_err_t esp_console_init(const esp_console_config_t *) { return ESP_OK; }
esp_err_t esp_console_cmd_register(const esp_console_cmd_t *cmd) { commands[cmd->command] = cmd->func; return ESP_OK; }
esp_err_t esp_console_run(const char *text, int *result)
{
    char copy[1025];
    std::strncpy(copy, text, sizeof(copy));
    copy[1024] = 0;
    char *args[32];
    const size_t count = esp_console_split_argv(copy, args, 32);
    if (!count) return ESP_ERR_INVALID_ARG;
    auto it = commands.find(args[0]);
    if (it == commands.end()) return ESP_ERR_NOT_FOUND;
    *result = it->second(static_cast<int>(count), args);
    return ESP_OK;
}
esp_err_t uart_param_config(uart_port_t, const uart_config_t *) { return ESP_OK; }
esp_err_t uart_driver_install(uart_port_t, int, int, int, QueueHandle_t *queue, int) { *queue = reinterpret_cast<void *>(1); return ESP_OK; }
esp_err_t uart_flush_input(uart_port_t) { offset = input.size(); return ESP_OK; }
void uart_vfs_dev_use_driver(int) {}
int uart_read_bytes(uart_port_t, void *out, uint32_t, uint32_t)
{
    if (offset >= input.size()) return 0;
    *static_cast<char *>(out) = input[offset++];
    return 1;
}
unsigned uxQueueMessagesWaiting(QueueHandle_t) { return static_cast<unsigned>(events.size() - event_offset); }
int xQueueReceive(QueueHandle_t, void *out, TickType_t)
{
    if (event_offset == events.size()) throw End{};
    *static_cast<uart_event_t *>(out) = events[event_offset++];
    return pdTRUE;
}
int xQueueReset(QueueHandle_t) { event_offset = events.size(); return pdPASS; }
int xTaskCreate(TaskFunction_t fn, const char *, uint32_t, void *, unsigned, TaskHandle_t *) { task_fn = fn; return pdPASS; }
void vTaskDelay(TickType_t) {}
TickType_t xTaskGetTickCount() { return 100; }
void vTaskDelete(TaskHandle_t) {}
[[noreturn]] void esp_restart() { ++restarts; throw Restart{}; }
extern "C" void setUp() {}
extern "C" void tearDown() {}

static std::string run_line(const std::string &text, bool overflow = false)
{
    input = text;
    offset = event_offset = 0;
    events.clear();
    if (overflow) {
        events.push_back({UART_DATA, 8, false});
        events.push_back({UART_FIFO_OVF, 0, false});
        events.push_back({UART_DATA, input.size() - 8, false});
    } else {
        events.push_back({UART_DATA, input.size(), false});
    }
    FILE *capture = tmpfile();
    int saved = dup(STDOUT_FILENO);
    fflush(stdout);
    dup2(fileno(capture), STDOUT_FILENO);
    try { task_fn(nullptr); } catch (const End &) {} catch (const Restart &) {}
    fflush(stdout);
    dup2(saved, STDOUT_FILENO);
    close(saved);
    rewind(capture);
    std::string output;
    char chunk[256];
    while (size_t n = fread(chunk, 1, sizeof(chunk), capture)) output.append(chunk, n);
    fclose(capture);
    return output;
}

static void test_commands_and_input_boundaries()
{
    const std::string command = "mqtt_set --uri mqtt://broker --base-path home --station one --username alice --password secret123";
    std::string maximum = command + std::string(1024 - command.size(), ' ') + "\n";
    const std::string result = run_line(maximum);
    TEST_ASSERT_NOT_NULL(std::strstr(result.c_str(), "OK reboot required"));
    TEST_ASSERT_NULL(std::strstr(result.c_str(), "secret123"));
    TEST_ASSERT_EQUAL_INT(1, writes);

    const auto get_output = run_line("mqtt_get\n");
    TEST_ASSERT_NOT_NULL(std::strstr(get_output.c_str(), "base-path=home station=one"));
    TEST_ASSERT_NULL(std::strstr(get_output.c_str(), "secret123"));
    TEST_ASSERT_NULL(std::strstr(get_output.c_str(), "alice"));
    TEST_ASSERT_NULL(std::strstr(get_output.c_str(), "mqtt://broker"));
    TEST_ASSERT_NOT_NULL(std::strstr(logs.c_str(), "mqtt_set: OK"));
    TEST_ASSERT_NULL(std::strstr(logs.c_str(), "secret123"));
    TEST_ASSERT_NULL(std::strstr(logs.c_str(), "alice"));
    TEST_ASSERT_NULL(std::strstr(logs.c_str(), "mqtt://broker"));
    const auto status_output = run_line("status\n");
    TEST_ASSERT_NOT_NULL(std::strstr(status_output.c_str(), "unavailable at startup"));

    std::string too_long = command + std::string(1025 - command.size(), ' ') + "\n";
    const auto oversized_output = run_line(too_long);
    TEST_ASSERT_NOT_NULL(std::strstr(oversized_output.c_str(), "ERROR invalid or overlength line"));
    TEST_ASSERT_EQUAL_INT(1, writes);
    run_line(command + "\n", true);
    run_line("ignored-after-overflow\n");
    TEST_ASSERT_EQUAL_INT(1, writes);
    run_line(command + " --bad \"oops\n");
    TEST_ASSERT_EQUAL_INT(1, writes);
}

static void test_shared_commands()
{
    TEST_ASSERT_NOT_NULL(std::strstr(local_console::shared_command("help").response.c_str(), "flush_all"));
    TEST_ASSERT_EQUAL_STRING("test-version test-build-time", local_console::shared_command("version").response.c_str());
    TEST_ASSERT_NOT_NULL(std::strstr(local_console::shared_command("status").response.c_str(), "Wi-Fi:"));
    TEST_ASSERT_TRUE(local_console::shared_command("reboot").reboot);
    TEST_ASSERT_EQUAL_STRING("ERROR MQTT unavailable", local_console::shared_command("flush_all").response.c_str());
    TEST_ASSERT_FALSE(local_console::shared_command("reboot now").reboot);
    TEST_ASSERT_FALSE(local_console::shared_command("wifi_reset").reboot);
    TEST_ASSERT_EQUAL_STRING("ERROR unknown or local-only command", local_console::shared_command("mqtt_get").response.c_str());
    TEST_ASSERT_EQUAL_STRING("ERROR invalid syntax", local_console::shared_command("\"reboot").response.c_str());
}

static void test_version_console_command()
{
    const auto output = run_line("version\n");
    TEST_ASSERT_NOT_NULL(std::strstr(output.c_str(), "test-version test-build-time\n"));
}

static void test_wifi_set()
{
    const auto invalid = run_line("wifi_set onlyone\n");
    TEST_ASSERT_NOT_NULL(std::strstr(invalid.c_str(), "ERROR invalid arguments"));
    TEST_ASSERT_EQUAL_INT(0, wifi_sets);
    set_result = ESP_ERR_INVALID_STATE;
    const auto error = run_line("wifi_set \"test network\" \"secret password\"\n");
    TEST_ASSERT_NOT_NULL(std::strstr(error.c_str(), "ERROR Wi-Fi settings not saved"));
    TEST_ASSERT_EQUAL_STRING("test network", saved_ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("secret password", saved_password.c_str());
    TEST_ASSERT_NULL(std::strstr(error.c_str(), "secret password"));
    TEST_ASSERT_NULL(std::strstr(logs.c_str(), "secret password"));
    TEST_ASSERT_EQUAL_INT(1, restarts);
    set_result = ESP_OK;
    const auto success = run_line("wifi_set open \"\"\n");
    TEST_ASSERT_NOT_NULL(std::strstr(success.c_str(), "OK rebooting"));
    TEST_ASSERT_EQUAL_STRING("", saved_password.c_str());
    TEST_ASSERT_EQUAL_INT(2, restarts);
}

static void test_wifi_reset()
{
    reset_result = ESP_ERR_INVALID_STATE;
    auto invalid = run_line("wifi_reset unexpected\n");
    TEST_ASSERT_NOT_NULL(std::strstr(invalid.c_str(), "ERROR invalid arguments"));
    TEST_ASSERT_EQUAL_INT(0, resets);
    auto error = run_line("wifi_reset\n");
    TEST_ASSERT_NOT_NULL(std::strstr(error.c_str(), "ERROR Wi-Fi reset failed: TEST_ERROR"));
    TEST_ASSERT_EQUAL_INT(1, resets);
    TEST_ASSERT_EQUAL_INT(0, restarts);
    reset_result = ESP_OK;
    auto success = run_line("wifi_reset\n");
    TEST_ASSERT_NOT_NULL(std::strstr(success.c_str(), "OK rebooting"));
    TEST_ASSERT_EQUAL_INT(2, resets);
    TEST_ASSERT_EQUAL_INT(1, restarts);
}

int main()
{
    UNITY_BEGIN();
    TEST_ASSERT_EQUAL_INT(ESP_OK, local_console::start());
    RUN_TEST(test_commands_and_input_boundaries);
    RUN_TEST(test_shared_commands);
    RUN_TEST(test_version_console_command);
    RUN_TEST(test_wifi_reset);
    RUN_TEST(test_wifi_set);
    return UNITY_END();
}

#include "local_console.hpp"

#include "console_line.hpp"
#include "mqtt_settings.hpp"
#include "mqtt_transport.hpp"
#include "log_rate_limit.hpp"
#include "nvs_storage.hpp"
#include "wifi_lifecycle.hpp"

#include "esp_console.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "build_metadata.hpp"

#include <cstdio>
#include <cstring>

namespace local_console {
namespace {
config_store::NvsStorage mqtt_storage("mqtt_cfg", "settings");
mqtt_settings::Settings active_settings;
bool active_settings_available = false;
constexpr uart_port_t uart = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
constexpr unsigned event_capacity = 64;
QueueHandle_t uart_events;
LogRateLimit command_error_log;
bool restart_requested = false;

const char *known_command(const char *text)
{
    for (const char *name : {"help", "version", "status", "reboot", "flush_all", "wifi_reset", "wifi_set", "mqtt_get", "mqtt_set"})
        if (std::strcmp(text, name) == 0) return name;
    return "unknown";
}

void log_result(const char *name, bool success)
{
    if (success) ESP_LOGI("CMD", "%s: OK", name);
    else if (command_error_log.allow(xTaskGetTickCount(), pdMS_TO_TICKS(30000)))
        ESP_LOGW("CMD", "%s: ERROR", name);
}

int failure(const char *reason)
{
    std::printf("ERROR %s\n", reason);
    return 1;
}

int help(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    const auto result = shared_command("help");
    std::printf("%s\n", result.response.c_str());
    return 0;
}

int status(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    const auto result = shared_command("status");
    std::printf("%s\n", result.response.c_str());
    return 0;
}

int version(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    std::printf("%s\n", APP_BUILD_METADATA);
    return 0;
}

int reboot(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    const auto result = shared_command("reboot");
    log_result("reboot", true);
    mqtt_transport::shutdown();
    std::printf("%s\n", result.response.c_str());
    std::fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}

int flush_all(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    const auto result = shared_command("flush_all");
    std::printf("%s\n", result.response.c_str());
    return result.response.compare(0, 2, "OK") == 0 ? 0 : 1;
}

int get(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    mqtt_settings::Settings settings;
    const auto result = mqtt_settings::load(mqtt_storage, settings);
    if (result.status != config_store::Storage::ReadStatus::Ok) return failure("settings unavailable");
    std::printf("uri=<redacted> username=<redacted> password=<redacted> base-path=%s station=%s\nOK\n",
                settings.base_path.c_str(), settings.station.c_str());
    return 0;
}

int wifi_reset(int argc, char **)
{
    if (argc != 1) return failure("invalid arguments");
    const esp_err_t err = wifi_lifecycle::reset_credentials();
    if (err != ESP_OK) {
        std::printf("ERROR Wi-Fi reset failed: %s\n", esp_err_to_name(err));
        return 1;
    }
    log_result("wifi_reset", true);
    mqtt_transport::shutdown();
    std::printf("OK rebooting\n");
    std::fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
}

int wifi_set(int argc, char **argv)
{
    if (argc != 3) return failure("invalid arguments");
    const esp_err_t err = wifi_lifecycle::set_credentials(argv[1], argv[2]);
    if (err != ESP_OK) {
        std::printf("ERROR Wi-Fi settings not saved: %s\n", esp_err_to_name(err));
        return 1;
    }
    std::printf("OK rebooting\n");
    restart_requested = true;
    return 0;
}

int set(int argc, char **argv)
{
    mqtt_settings::Settings settings;
    unsigned seen = 0;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 >= argc) return failure("invalid arguments");
        unsigned bit = 0;
        std::string *field = nullptr;
        if (std::strcmp(argv[i], "--uri") == 0) { bit = 1; field = &settings.uri; }
        else if (std::strcmp(argv[i], "--base-path") == 0) { bit = 2; field = &settings.base_path; }
        else if (std::strcmp(argv[i], "--station") == 0) { bit = 4; field = &settings.station; }
        else if (std::strcmp(argv[i], "--username") == 0) { bit = 8; field = &settings.username; }
        else if (std::strcmp(argv[i], "--password") == 0) { bit = 16; field = &settings.password; }
        else return failure("invalid arguments");
        if (seen & bit) return failure("duplicate argument");
        const size_t max = bit == 1 ? 256 : bit == 4 ? 32 : 128;
        if (std::strlen(argv[i + 1]) > max) return failure("invalid settings");
        seen |= bit;
        *field = argv[i + 1];
    }
    if ((seen & 7) != 7 || !mqtt_settings::valid(settings)) return failure("invalid settings");
    if (!mqtt_settings::save(mqtt_storage, settings)) return failure("settings not saved");
    std::printf("OK reboot required\n");
    return 0;
}

esp_err_t add(const char *name, const char *description, esp_console_cmd_func_t fn)
{
    esp_console_cmd_t command = {};
    command.command = name;
    command.help = description;
    command.func = fn;
    return esp_console_cmd_register(&command);
}

void process_line(Line &line)
{
    char copy[Line::limit + 1];
    std::strcpy(copy, line.text());
    char *argv[32];
    const size_t argc = esp_console_split_argv(copy, argv, 32);
    if (!valid_syntax(line.text())) {
        failure("invalid syntax");
        log_result("invalid", false);
    } else if (argc >= 31) {
        failure("too many arguments");
        log_result("invalid", false);
    } else {
        int command_result = 0;
        const esp_err_t err = esp_console_run(line.text(), &command_result);
        if (err == ESP_ERR_NOT_FOUND) failure("unknown command");
        else if (err != ESP_OK && err != ESP_ERR_INVALID_ARG) failure("console failure");
        if (argc != 0) log_result(known_command(argv[0]), err == ESP_OK && command_result == 0);
    }
    volatile char *wipe = copy;
    for (size_t i = 0; i < sizeof(copy); ++i) wipe[i] = 0;
    // The SDK keeps a private parsing buffer. Overwrite it without printing input.
    char padding[Line::limit + 1];
    std::memset(padding, ' ', Line::limit);
    padding[Line::limit] = 0;
    int ignored = 0;
    if (esp_console_run(padding, &ignored) != ESP_ERR_INVALID_ARG)
        ESP_LOGE("CMD", "console buffer clearing failed");
}

void run(void *)
{
    Line line;
    std::printf("Type help for commands (input is not echoed).\nesp> ");
    std::fflush(stdout);
    for (;;) {
        uart_event_t event;
        if (uxQueueMessagesWaiting(uart_events) == event_capacity) {
            line.invalidate();
            if (uart_flush_input(uart) != ESP_OK) {
                ESP_LOGE("CMD", "UART input recovery failed");
                vTaskDelete(nullptr);
                return;
            }
            xQueueReset(uart_events);
        }
        if (xQueueReceive(uart_events, &event, portMAX_DELAY) != pdTRUE) continue;
        if (event.type != UART_DATA) {
            if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
                event.type == UART_BREAK || event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
                line.invalidate();
                if (uart_flush_input(uart) != ESP_OK) {
                    ESP_LOGE("CMD", "UART input recovery failed");
                    vTaskDelete(nullptr);
                    return;
                }
                xQueueReset(uart_events);
            }
            continue;
        }
        size_t remaining = event.size;
        while (remaining > 0) {
            unsigned char c;
            if (uart_read_bytes(uart, &c, 1, 0) != 1) {
                line.invalidate();
                if (uart_flush_input(uart) != ESP_OK) {
                    ESP_LOGE("CMD", "UART input recovery failed");
                    vTaskDelete(nullptr);
                    return;
                }
                xQueueReset(uart_events);
                break;
            }
            --remaining;
            const auto result = line.push(c);
            if (result == Line::Result::More) continue;
            std::printf("\n");
            if (result == Line::Result::Invalid) {
                failure("invalid or overlength line");
                log_result("invalid", false);
            }
            else process_line(line);
            line.clear();
            if (restart_requested) {
                mqtt_transport::shutdown();
                std::fflush(stdout);
                vTaskDelay(pdMS_TO_TICKS(100));
                esp_restart();
            }
            std::printf("esp> ");
            std::fflush(stdout);
        }
    }
}
}

CommandResult shared_command(std::string_view text)
{
    if (text.empty() || text.size() > Line::limit || text.find('\0') != std::string_view::npos)
        return {"ERROR invalid command", false};
    char copy[Line::limit + 1];
    std::memcpy(copy, text.data(), text.size());
    copy[text.size()] = '\0';
    for (char c : text)
        if (c < 0x20 || c > 0x7e) return {"ERROR invalid syntax", false};
    if (!valid_syntax(copy)) return {"ERROR invalid syntax", false};
    char *argv[32];
    const size_t argc = esp_console_split_argv(copy, argv, 32);
    if (argc == 0 || argc >= 31) return {"ERROR invalid command", false};
    if (argc != 1) return {"ERROR invalid arguments", false};
    if (std::strcmp(argv[0], "help") == 0)
        return {"help | version | status | reboot | flush_all | wifi_reset | wifi_set SSID PASSWORD | mqtt_get | mqtt_set --uri URI --base-path PATH --station NAME [--username USER] [--password PASSWORD]\nOK", false, "help"};
    if (std::strcmp(argv[0], "version") == 0)
        return {APP_BUILD_METADATA, false, "version"};
    if (std::strcmp(argv[0], "status") == 0)
        return {std::string("Wi-Fi: ") + wifi_lifecycle::status() + "; MQTT settings: " +
                (active_settings_available ? "loaded at startup" : "unavailable at startup") + "\nOK", false, "status"};
    if (std::strcmp(argv[0], "reboot") == 0) return {"OK", true, "reboot"};
    if (std::strcmp(argv[0], "flush_all") == 0)
        return {mqtt_transport::flush_all() ? "OK" : "ERROR MQTT unavailable", false, "flush_all"};
    return {"ERROR unknown or local-only command", false};
}

const mqtt_settings::Settings *mqtt_settings_at_startup()
{
    return active_settings_available ? &active_settings : nullptr;
}

esp_err_t start()
{
    active_settings_available = mqtt_settings::load(mqtt_storage, active_settings).status ==
        config_store::Storage::ReadStatus::Ok;
    esp_console_config_t config = ESP_CONSOLE_CONFIG_DEFAULT();
    config.max_cmdline_length = Line::limit + 1;
    config.max_cmdline_args = 32;
    esp_err_t err = esp_console_init(&config);
    if (err != ESP_OK) return err;
    if ((err = add("help", "List commands", help)) != ESP_OK ||
        (err = add("version", "Show firmware version and build time", version)) != ESP_OK ||
        (err = add("status", "Show status", status)) != ESP_OK ||
        (err = add("reboot", "Restart device", reboot)) != ESP_OK ||
        (err = add("flush_all", "Publish input snapshots", flush_all)) != ESP_OK ||
        (err = add("wifi_reset", "Reset Wi-Fi credentials and reboot", wifi_reset)) != ESP_OK ||
        (err = add("wifi_set", "Store Wi-Fi credentials and reboot", wifi_set)) != ESP_OK ||
        (err = add("mqtt_get", "Show redacted MQTT settings", get)) != ESP_OK ||
        (err = add("mqtt_set", "Store MQTT settings", set)) != ESP_OK) return err;
    uart_config_t uart_config = {};
    uart_config.baud_rate = CONFIG_ESP_CONSOLE_UART_BAUDRATE;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_REF_TICK;
    err = uart_param_config(uart, &uart_config);
    if (err != ESP_OK) return err;
    err = uart_driver_install(uart, 4096, 0, event_capacity, &uart_events, 0);
    if (err != ESP_OK) return err;
    uart_vfs_dev_use_driver(uart);
    if (xTaskCreate(run, "local_console", 8192, nullptr, 2, nullptr) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}
}

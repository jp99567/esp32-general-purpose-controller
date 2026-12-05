#include "wifi_lifecycle.hpp"
#include "wifi_credentials.hpp"
#include "wifi_retry.hpp"
#include "log_rate_limit.hpp"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static_assert(CONFIG_LOG_MAXIMUM_LEVEL <= 3, "Wi-Fi credentials require debug and verbose logs disabled");

namespace wifi_lifecycle {
namespace {
enum class State { Idle, Start, Disconnected, Connected, HasIp };
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
State state = State::Idle;
uint32_t generation = 0;
uint32_t ip_generation = 0;
bool ready = false;
bool resetting = false;
bool wifi_started = false;
TaskHandle_t worker_handle = nullptr;
SemaphoreHandle_t wifi_operations = nullptr;
LogRateLimit disconnect_log;
LogRateLimit lost_ip_log;
void event_handler(void *, esp_event_base_t base, int32_t id, void *data)
{
    State next;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        next = State::Start;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const auto *event = static_cast<const wifi_event_sta_disconnected_t *>(data);
        if (disconnect_log.allow(xTaskGetTickCount(), pdMS_TO_TICKS(30000)))
            ESP_LOGW("WIFI", "station disconnected, reason=%u", static_cast<unsigned>(event->reason));
        next = State::Disconnected;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        ESP_LOGI("WIFI", "station associated");
        next = State::Connected;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI("NET", "station acquired IP");
        next = State::HasIp;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        if (lost_ip_log.allow(xTaskGetTickCount(), pdMS_TO_TICKS(30000)))
            ESP_LOGW("NET", "station lost IP");
        portENTER_CRITICAL(&lock);
        if (state == State::HasIp) {
            state = State::Connected;
            ++generation;
        }
        portEXIT_CRITICAL(&lock);
        return;
    } else {
        return;
    }
    portENTER_CRITICAL(&lock);
    state = next;
    ++generation;
    if (next == State::HasIp) ++ip_generation;
    portEXIT_CRITICAL(&lock);
    xTaskNotifyGive(worker_handle);
}

void worker(void *)
{
    Retry retry;
    LogRateLimit connect_log;
    uint32_t seen = 0;
    uint32_t seen_ip = 0;
    TickType_t wait = portMAX_DELAY;
    for (;;) {
        portENTER_CRITICAL(&lock);
        const State current = state;
        const bool active = resetting;
        const uint32_t current_generation = generation;
        const uint32_t current_ip = ip_generation;
        portEXIT_CRITICAL(&lock);
        if (active) {
            wait = portMAX_DELAY;
            ulTaskNotifyTake(pdTRUE, wait);
            continue;
        }
        if (current_ip != seen_ip) {
            retry.reset();
            seen_ip = current_ip;
        }
        if (current_generation != seen) {
            seen = current_generation;
            if (current == State::Start) wait = 0;
            else if (current == State::Disconnected) wait = pdMS_TO_TICKS(retry.next_seconds() * 1000);
            else wait = portMAX_DELAY;
        }
        if (ulTaskNotifyTake(pdTRUE, wait) != 0) continue;
        if (wait == portMAX_DELAY) continue;
        portENTER_CRITICAL(&lock);
        const bool unchanged = generation == seen && !resetting;
        portEXIT_CRITICAL(&lock);
        if (!unchanged) continue;
        if (xSemaphoreTake(wifi_operations, portMAX_DELAY) != pdTRUE) continue;
        portENTER_CRITICAL(&lock);
        const bool still_allowed = generation == seen && !resetting;
        portEXIT_CRITICAL(&lock);
        const esp_err_t err = still_allowed ? esp_wifi_connect() : ESP_ERR_INVALID_STATE;
        xSemaphoreGive(wifi_operations);
        if (!still_allowed) continue;
        if (err == ESP_OK) {
            wait = portMAX_DELAY;
        } else {
            if (connect_log.allow(xTaskGetTickCount(), pdMS_TO_TICKS(30000)))
                ESP_LOGW("WIFI", "connect failed: %s", esp_err_to_name(err));
            wait = pdMS_TO_TICKS(retry.next_seconds() * 1000);
        }
    }
}
}

const char *status()
{
    portENTER_CRITICAL(&lock);
    const State current = state;
    portEXIT_CRITICAL(&lock);
    if (current == State::HasIp) return "IP acquired";
    if (current == State::Connected) return "associated";
    if (current == State::Disconnected) return "disconnected";
    return "not connected";
}

bool has_ip()
{
    portENTER_CRITICAL(&lock);
    const bool result = state == State::HasIp;
    portEXIT_CRITICAL(&lock);
    return result;
}

esp_err_t reset_credentials()
{
    portENTER_CRITICAL(&lock);
    if (!ready || resetting) {
        portEXIT_CRITICAL(&lock);
        return ESP_ERR_INVALID_STATE;
    }
    resetting = true;
    ++generation;
    portEXIT_CRITICAL(&lock);
    xTaskNotifyGive(worker_handle);
    esp_err_t err = ESP_FAIL;
    if (xSemaphoreTake(wifi_operations, portMAX_DELAY) == pdTRUE) {
        err = esp_wifi_restore();
        xSemaphoreGive(wifi_operations);
    }
    if (err != ESP_OK) {
        portENTER_CRITICAL(&lock);
        resetting = false;
        ++generation;
        portEXIT_CRITICAL(&lock);
        xTaskNotifyGive(worker_handle);
    }
    return err;
}

esp_err_t set_credentials(const char *ssid, const char *password)
{
    if (!wifi_credentials::valid(ssid, password)) return ESP_ERR_INVALID_ARG;
    portENTER_CRITICAL(&lock);
    if (!ready || resetting) {
        portEXIT_CRITICAL(&lock);
        return ESP_ERR_INVALID_STATE;
    }
    resetting = true;
    ++generation;
    portEXIT_CRITICAL(&lock);
    xTaskNotifyGive(worker_handle);
    esp_err_t err = ESP_FAIL;
    if (xSemaphoreTake(wifi_operations, portMAX_DELAY) == pdTRUE) {
        bool stopped = false;
        err = wifi_started ? esp_wifi_stop() : ESP_OK;
        if (err == ESP_OK) {
            stopped = wifi_started;
            err = wifi_credentials::save(ssid, password);
        }
        if (err != ESP_OK && stopped) {
            const esp_err_t restart_err = esp_wifi_start();
            if (restart_err != ESP_OK) {
                ESP_LOGE("WIFI", "station restart failed: %s", esp_err_to_name(restart_err));
                portENTER_CRITICAL(&lock);
                ready = false;
                portEXIT_CRITICAL(&lock);
            }
        }
        xSemaphoreGive(wifi_operations);
    }
    if (err != ESP_OK) {
        portENTER_CRITICAL(&lock);
        resetting = false;
        ++generation;
        portEXIT_CRITICAL(&lock);
        xTaskNotifyGive(worker_handle);
    }
    return err;
}

esp_err_t start()
{
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK) return err;
    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_WIFI_STA();
    esp_netif_t *netif = esp_netif_new(&netif_config);
    if (!netif) return ESP_ERR_NO_MEM;
    bool wifi_initialized = false;
    bool wifi_handler = false;
    bool ip_handler = false;
    bool provisioned = false;
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_netif_attach_wifi_station(netif);
    if (err != ESP_OK) goto fail;
    err = esp_wifi_set_default_wifi_sta_handlers();
    if (err != ESP_OK) goto fail;
    err = esp_wifi_init(&wifi_config);
    if (err != ESP_OK) goto fail;
    wifi_initialized = true;
    err = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    if (err != ESP_OK) goto fail;
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) goto fail;
    wifi_operations = xSemaphoreCreateMutex();
    if (!wifi_operations) { err = ESP_ERR_NO_MEM; goto fail; }
    if (xTaskCreate(worker, "wifi_retry", 4096, nullptr, 3, &worker_handle) != pdPASS) {
        err = ESP_ERR_NO_MEM;
        goto fail;
    }
    err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, nullptr);
    if (err != ESP_OK) goto fail;
    wifi_handler = true;
    err = esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, event_handler, nullptr);
    if (err != ESP_OK) goto fail;
    ip_handler = true;
    err = wifi_credentials::configured(provisioned);
    if (err != ESP_OK) goto fail;
    if (provisioned) {
        err = esp_wifi_start();
        if (err == ESP_OK) {
            portENTER_CRITICAL(&lock);
            wifi_started = true;
            ready = true;
            portEXIT_CRITICAL(&lock);
            return ESP_OK;
        }
        goto fail;
    }
    ESP_LOGW("WIFI", "Wi-Fi credentials not configured; use wifi_set");
    portENTER_CRITICAL(&lock);
    ready = true;
    portEXIT_CRITICAL(&lock);
    return ESP_OK;

fail:
    bool handlers_removed = true;
    if (ip_handler && esp_event_handler_unregister(IP_EVENT, ESP_EVENT_ANY_ID, event_handler) != ESP_OK) {
        ESP_LOGE("WIFI", "IP handler cleanup failed");
        handlers_removed = false;
    }
    if (wifi_handler && esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler) != ESP_OK) {
        ESP_LOGE("WIFI", "Wi-Fi handler cleanup failed");
        handlers_removed = false;
    }
    if (!handlers_removed) return err;
    if (worker_handle) {
        vTaskDelete(worker_handle);
        worker_handle = nullptr;
    }
    if (wifi_operations) {
        vSemaphoreDelete(wifi_operations);
        wifi_operations = nullptr;
    }
    if (wifi_initialized && esp_wifi_deinit() != ESP_OK) ESP_LOGE("WIFI", "Wi-Fi cleanup failed");
    if (esp_wifi_clear_default_wifi_driver_and_handlers(netif) != ESP_OK)
        ESP_LOGE("WIFI", "station cleanup failed");
    esp_netif_destroy(netif);
    return err;
}
}

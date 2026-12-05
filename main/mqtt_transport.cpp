#include "mqtt_transport.hpp"

#include "io_manager.hpp"
#include "log_rate_limit.hpp"
#include "mqtt_logic.hpp"
#include "mqtt_settings.hpp"
#include "wifi_lifecycle.hpp"

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "mqtt_client.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

namespace mqtt_transport {
namespace {
static_assert(CONFIG_LOG_DYNAMIC_LEVEL_CONTROL, "MQTT URI logging must be disabled");
constexpr unsigned queue_capacity = 24;
constexpr TickType_t poll_ticks = pdMS_TO_TICKS(50);
constexpr TickType_t progress_timeout = pdMS_TO_TICKS(30000);
enum class Type { Connected, Disconnected, Subscribed, Published, Output };
struct Message {
    Type type;
    int id;
    bool ok;
    std::size_t pin;
    char payload[11];
    std::size_t length;
};

struct Context {
    app_config::Configuration config{};
    acquisition::IoManager *io = nullptr;
    mqtt_settings::Settings settings;
    std::array<std::string, app_config::kPinCount> topics;
    std::string availability;
    QueueHandle_t queue = nullptr;
    esp_mqtt_client_handle_t client = nullptr;
    TaskHandle_t task = nullptr;
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    bool overflow = false;
    bool shutdown = false;
    bool shutdown_done = false;
    Message fragment{};
    int fragment_total = 0;
    int fragment_received = 0;
    bool fragment_valid = false;
};
Context context;
LogRateLimit error_log;

void report_error(const char *message)
{
    if (error_log.allow(xTaskGetTickCount(), pdMS_TO_TICKS(30000))) ESP_LOGW("MQTT", "%s", message);
}

void queue_message(Context &ctx, const Message &message)
{
    if (xQueueSend(ctx.queue, &message, 0) != pdTRUE) {
        portENTER_CRITICAL(&ctx.lock);
        ctx.overflow = true;
        portEXIT_CRITICAL(&ctx.lock);
    }
}

void event_handler(void *arg, esp_event_base_t, int32_t event_id, void *data)
{
    auto &ctx = *static_cast<Context *>(arg);
    const auto &event = *static_cast<esp_mqtt_event_handle_t>(data);
    Message message{};
    if (event_id == MQTT_EVENT_CONNECTED) message.type = Type::Connected;
    else if (event_id == MQTT_EVENT_DISCONNECTED) message.type = Type::Disconnected;
    else if (event_id == MQTT_EVENT_SUBSCRIBED) {
        message.type = Type::Subscribed;
        message.id = event.msg_id;
        message.ok = event.data && event.data_len == 1 &&
                     static_cast<unsigned char>(event.data[0]) <= 1 &&
                     (!event.error_handle || event.error_handle->error_type != MQTT_ERROR_TYPE_SUBSCRIBE_FAILED);
    } else if (event_id == MQTT_EVENT_PUBLISHED) {
        message.type = Type::Published;
        message.id = event.msg_id;
    } else if (event_id == MQTT_EVENT_DATA) {
        if (event.current_data_offset == 0) {
            ctx.fragment_valid = false;
            ctx.fragment_received = 0;
            ctx.fragment_total = event.total_data_len;
            if (event.topic && event.topic_len > 0) {
                for (std::size_t i = 0; i < ctx.topics.size(); ++i) {
                    const auto &pin = ctx.config.pins[i];
                    if (!pin.used || (pin.function != board::Function::DigitalOutput && pin.function != board::Function::Pwm)) continue;
                    if (ctx.topics[i].size() == static_cast<std::size_t>(event.topic_len) &&
                        std::memcmp(ctx.topics[i].data(), event.topic, event.topic_len) == 0) {
                        ctx.fragment = {};
                        ctx.fragment.type = Type::Output;
                        ctx.fragment.pin = i;
                        if (event.total_data_len > 0 && event.total_data_len <= 10) ctx.fragment_valid = true;
                        else queue_message(ctx, ctx.fragment);
                        break;
                    }
                }
            }
        }
        if (!ctx.fragment_valid || event.current_data_offset != ctx.fragment_received ||
            event.total_data_len != ctx.fragment_total || event.data_len < 0 ||
            event.data_len > ctx.fragment_total - ctx.fragment_received || (event.data_len && !event.data)) {
            if (ctx.fragment_valid) {
                ctx.fragment.length = 0;
                queue_message(ctx, ctx.fragment);
            }
            ctx.fragment_valid = false;
            return;
        }
        if (event.data_len) std::memcpy(ctx.fragment.payload + ctx.fragment_received, event.data, event.data_len);
        ctx.fragment_received += event.data_len;
        if (ctx.fragment_received == ctx.fragment_total) {
            ctx.fragment.length = static_cast<std::size_t>(ctx.fragment_total);
            queue_message(ctx, ctx.fragment);
            ctx.fragment_valid = false;
        }
        return;
    } else {
        return;
    }
    queue_message(ctx, message);
}

bool flag(bool Context::*member)
{
    portENTER_CRITICAL(&context.lock);
    const bool value = context.*member;
    portEXIT_CRITICAL(&context.lock);
    return value;
}

void set_flag(bool Context::*member, bool value)
{
    portENTER_CRITICAL(&context.lock);
    context.*member = value;
    portEXIT_CRITICAL(&context.lock);
}

void run(void *)
{
    auto &ctx = context;
    mqtt_logic::Publications publications(ctx.config);
    std::array<TickType_t, app_config::kPinCount> sent_at{};
    bool started = false, connected = false, ready = false;
    int subscribe_id = -1, online_id = -1, offline_id = -1;
    std::size_t next_output = 0;
    TickType_t subscribe_at = 0;
    TickType_t retry_at = xTaskGetTickCount();
    bool recycle = false;

    for (;;) {
        if (flag(&Context::shutdown)) {
            if (!started || !connected || !ready || !wifi_lifecycle::has_ip()) {
                set_flag(&Context::shutdown_done, true);
                vTaskDelay(poll_ticks);
                continue;
            }
            if (offline_id < 0) {
                offline_id = esp_mqtt_client_enqueue(ctx.client, ctx.availability.c_str(), "0", 1, 1, 1, true);
                if (offline_id < 0) {
                    set_flag(&Context::shutdown_done, true);
                    vTaskDelay(poll_ticks);
                    continue;
                }
            }
        }
        if (flag(&Context::overflow)) {
            report_error("event queue full; restarting session");
            recycle = true;
        }
        if (started && !wifi_lifecycle::has_ip()) recycle = true;
        if (recycle && started) {
            if (connected && ready &&
                esp_mqtt_client_publish(ctx.client, ctx.availability.c_str(), "0", 1, 1, 1) < 0)
                report_error("offline availability failed");
            const esp_err_t err = esp_mqtt_client_stop(ctx.client);
            if (err != ESP_OK) {
                report_error("client stop failed");
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            started = connected = ready = false;
            subscribe_id = online_id = offline_id = -1;
            if (xQueueReset(ctx.queue) != pdPASS) report_error("event queue reset failed");
            set_flag(&Context::overflow, false);
            ctx.fragment_valid = false;
            recycle = false;
            retry_at = xTaskGetTickCount() + pdMS_TO_TICKS(1000);
        }
        if (!started && !flag(&Context::shutdown) && wifi_lifecycle::has_ip() &&
            static_cast<int32_t>(xTaskGetTickCount() - retry_at) >= 0) {
            if (esp_mqtt_client_start(ctx.client) == ESP_OK) started = true;
            else {
                report_error("client start failed");
                retry_at = xTaskGetTickCount() + pdMS_TO_TICKS(1000);
            }
        }

        Message message{};
        if (xQueueReceive(ctx.queue, &message, poll_ticks) == pdTRUE) {
            if (message.type == Type::Connected) {
                connected = true;
                ready = false;
                next_output = 0;
                subscribe_id = -1;
                online_id = -1;
                publications.reconnect();
                ESP_LOGI("MQTT", "connected");
            } else if (message.type == Type::Disconnected) {
                connected = ready = false;
                recycle = true;
                ESP_LOGW("MQTT", "disconnected");
            } else if (message.type == Type::Subscribed && connected && message.id == subscribe_id) {
                if (!message.ok) {
                    report_error("subscription rejected");
                    recycle = true;
                } else subscribe_id = -1;
            } else if (message.type == Type::Published) {
                publications.acknowledged(message.id);
                if (message.id == online_id && connected) {
                    online_id = -1;
                    ready = true;
                    ESP_LOGI("MQTT", "subscriptions established; flushing inputs");
                }
                if (message.id == offline_id && flag(&Context::shutdown)) {
                    if (esp_mqtt_client_disconnect(ctx.client) != ESP_OK) report_error("graceful disconnect failed");
                    set_flag(&Context::shutdown_done, true);
                }
            } else if (message.type == Type::Output && connected && !flag(&Context::shutdown)) {
                uint32_t value = 0;
                if (!mqtt_logic::parse_value(std::string_view(message.payload, message.length), value) ||
                    ctx.io->write(message.pin, value) != ESP_OK) report_error("output command rejected");
            }
        }
        if (!connected || recycle || flag(&Context::shutdown)) continue;
        if (!ready) {
            if (online_id >= 0) {
                if (xTaskGetTickCount() - subscribe_at >= progress_timeout) {
                    report_error("availability acknowledgement timed out");
                    recycle = true;
                }
                continue;
            }
            if (subscribe_id >= 0) {
                if (xTaskGetTickCount() - subscribe_at >= progress_timeout) {
                    report_error("subscription timed out");
                    recycle = true;
                }
                continue;
            }
            while (next_output < app_config::kPinCount) {
                const auto &pin = ctx.config.pins[next_output];
                if (pin.used && (pin.function == board::Function::DigitalOutput || pin.function == board::Function::Pwm)) break;
                ++next_output;
            }
            if (next_output < app_config::kPinCount) {
                subscribe_id = esp_mqtt_client_subscribe_single(ctx.client, ctx.topics[next_output++].c_str(), 1);
                subscribe_at = xTaskGetTickCount();
                if (subscribe_id < 0) { report_error("subscription failed"); recycle = true; }
                continue;
            }
            // ESP-MQTT retransmits unacknowledged messages after reconnect. Do not
            // send a fresh snapshot until every older outbox entry is gone.
            if (esp_mqtt_client_get_outbox_size(ctx.client) != 0) continue;
            online_id = esp_mqtt_client_enqueue(ctx.client, ctx.availability.c_str(), "1", 1, 1, 1, true);
            subscribe_at = xTaskGetTickCount();
            if (online_id < 0) {
                report_error("availability enqueue failed");
                continue;
            }
            continue;
        }
        const auto snapshot = ctx.io->flush();
        for (std::size_t i = 0; i < app_config::kPinCount; ++i) {
            if (publications.inflight(i) && xTaskGetTickCount() - sent_at[i] >= progress_timeout) {
                report_error("publication acknowledgement timed out");
                recycle = true;
                break;
            }
            if (!(snapshot.valid & (uint32_t{1} << i))) continue;
            publications.reconcile(i, snapshot.values[i]);
            if (!publications.should_send(i, snapshot.values[i])) continue;
            char payload[6];
            const int len = std::snprintf(payload, sizeof(payload), "%u", static_cast<unsigned>(snapshot.values[i]));
            if (len <= 0 || static_cast<std::size_t>(len) >= sizeof(payload)) continue;
            const int id = esp_mqtt_client_enqueue(ctx.client, ctx.topics[i].c_str(), payload, len, 1, 1, true);
            if (id < 0) { report_error("input enqueue failed"); break; }
            publications.accepted(i, snapshot.values[i], id);
            sent_at[i] = xTaskGetTickCount();
        }
    }
}
}

esp_err_t start(const app_config::Configuration &config, acquisition::IoManager &io, const mqtt_settings::Settings &settings)
{
    auto &ctx = context;
    if (ctx.task || !mqtt_settings::valid(settings)) return ESP_ERR_INVALID_ARG;
    ctx.config = config;
    ctx.io = &io;
    ctx.settings = settings;
    const std::string prefix = settings.base_path + "/iodev/" + settings.station + "/";
    ctx.availability = prefix + "availability";
    for (std::size_t i = 0; i < app_config::kPinCount; ++i)
        if (config.pins[i].used) ctx.topics[i] = prefix + config.pins[i].name;
    ctx.queue = xQueueCreate(queue_capacity, sizeof(Message));
    if (!ctx.queue) return ESP_ERR_NO_MEM;
    esp_mqtt_client_config_t mqtt{};
    mqtt.broker.address.uri = ctx.settings.uri.c_str();
    if (ctx.settings.uri.compare(0, 8, "mqtts://") == 0 || ctx.settings.uri.compare(0, 6, "wss://") == 0)
        mqtt.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    mqtt.credentials.username = ctx.settings.username.empty() ? nullptr : ctx.settings.username.c_str();
    mqtt.credentials.authentication.password = ctx.settings.password.empty() ? nullptr : ctx.settings.password.c_str();
    mqtt.session.last_will.topic = ctx.availability.c_str();
    mqtt.session.last_will.msg = "0";
    mqtt.session.last_will.msg_len = 1;
    mqtt.session.last_will.qos = 1;
    mqtt.session.last_will.retain = 1;
    mqtt.session.keepalive = 30;
    mqtt.session.disable_clean_session = false;
    mqtt.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    mqtt.network.disable_auto_reconnect = false;
    mqtt.network.reconnect_timeout_ms = 60000;
    mqtt.network.timeout_ms = 1000;
    mqtt.outbox.limit = 4096;
    // The pinned client logs the complete URI on parse errors.
    esp_log_level_set("mqtt_client", ESP_LOG_NONE);
    ctx.client = esp_mqtt_client_init(&mqtt);
    if (!ctx.client) { vQueueDelete(ctx.queue); ctx.queue = nullptr; return ESP_ERR_NO_MEM; }
    esp_err_t err = esp_mqtt_client_register_event(ctx.client, MQTT_EVENT_ANY, event_handler, &ctx);
    if (err == ESP_OK && xTaskCreate(run, "mqtt_io", 8192, nullptr, 3, &ctx.task) != pdPASS) err = ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        const esp_err_t cleanup = esp_mqtt_client_destroy(ctx.client);
        if (cleanup != ESP_OK) ESP_LOGE("MQTT", "client cleanup failed");
        ctx.client = nullptr;
        vQueueDelete(ctx.queue);
        ctx.queue = nullptr;
    }
    return err;
}

void shutdown()
{
    if (!context.task) return;
    set_flag(&Context::shutdown, true);
    for (unsigned i = 0; i < 20 && !flag(&Context::shutdown_done); ++i) vTaskDelay(pdMS_TO_TICKS(50));
}
}

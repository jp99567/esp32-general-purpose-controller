#include "mqtt_transport.hpp"

#include "io_manager.hpp"
#include "config_store.hpp"
#include "local_console.hpp"
#include "log_rate_limit.hpp"
#include "mqtt_fragment.hpp"
#include "mqtt_logic.hpp"
#include "mqtt_settings.hpp"
#include "wifi_lifecycle.hpp"

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_system.h"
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
constexpr std::size_t outbox_limit = 16384;
// At most one QoS 1 publication per input, plus availability; topic bounds
// are base path 128, station/name 32, and MQTT framing at most 9 bytes.
constexpr std::size_t max_prefix = 128 + 7 + 32 + 1;
constexpr std::size_t max_input_packet = max_prefix + 32 + 9 + 5;
static_assert(app_config::kMaxJsonBytes + max_prefix + 6 + 9 + app_config::kPinCount * max_input_packet +
              max_prefix + 12 + 9 + 1 <= outbox_limit);
constexpr TickType_t poll_ticks = pdMS_TO_TICKS(50);
constexpr TickType_t progress_timeout = pdMS_TO_TICKS(30000);
constexpr TickType_t reboot_ack_timeout = pdMS_TO_TICKS(5000);
enum class Type { Connected, Disconnected, Subscribed, Published, Output, Reject };
enum class Operation { Request, Get, Set };
enum class Reject { Busy, Invalid, Retained };
struct Message {
    Type type;
    int id;
    bool ok;
    std::size_t pin;
    char payload[11];
    std::size_t length;
    Operation operation;
    Reject rejection;
    int grant;
};

struct Context {
    app_config::Configuration config{};
    acquisition::IoManager *io = nullptr;
    mqtt_settings::Settings settings;
    std::array<std::string, app_config::kPinCount> topics;
    std::string availability;
    std::array<std::string, 3> management;
    std::string response, config_topic, config_result;
    config_store::ConfigStore *store = nullptr;
    QueueHandle_t queue = nullptr;
    QueueHandle_t management_queue = nullptr;
    QueueHandle_t ack_queue = nullptr;
    esp_mqtt_client_handle_t client = nullptr;
    TaskHandle_t task = nullptr;
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    bool overflow = false;
    bool shutdown = false;
    bool shutdown_done = false;
    bool ready = false;
    bool flush = false;
    bool management_busy = false;
    bool waiting_ack = false;
    bool management_assembling = false;
    Operation management_operation{};
    mqtt_fragment::Buffer<app_config::kMaxJsonBytes> management_buffer;
    Message fragment{};
    int fragment_total = 0;
    int fragment_received = 0;
    bool fragment_valid = false;
};
Context context;
LogRateLimit error_log;

void report_error(const char *message)
{
    const TickType_t now = xTaskGetTickCount();
    portENTER_CRITICAL(&context.lock);
    const bool allowed = error_log.allow(now, pdMS_TO_TICKS(30000));
    portEXIT_CRITICAL(&context.lock);
    if (allowed) ESP_LOGW("MQTT", "%s", message);
}

void queue_message(Context &ctx, const Message &message)
{
    if (xQueueSend(ctx.queue, &message, 0) != pdTRUE) {
        portENTER_CRITICAL(&ctx.lock);
        ctx.overflow = true;
        portEXIT_CRITICAL(&ctx.lock);
    }
}

void reject(Context &ctx, Operation operation, Reject reason)
{
    Message message{};
    message.type = Type::Reject;
    message.operation = operation;
    message.rejection = reason;
    queue_message(ctx, message);
}

void release_management(Context &ctx)
{
    portENTER_CRITICAL(&ctx.lock);
    ctx.management_busy = false;
    portEXIT_CRITICAL(&ctx.lock);
}

void event_handler(void *arg, esp_event_base_t, int32_t event_id, void *data)
{
    auto &ctx = *static_cast<Context *>(arg);
    const auto &event = *static_cast<esp_mqtt_event_handle_t>(data);
    Message message{};
    if (event_id == MQTT_EVENT_CONNECTED) message.type = Type::Connected;
    else if (event_id == MQTT_EVENT_DISCONNECTED) {
        message.type = Type::Disconnected;
        if (ctx.management_assembling) {
            ctx.management_assembling = false;
            ctx.management_buffer.reset();
            release_management(ctx);
        }
    }
    else if (event_id == MQTT_EVENT_SUBSCRIBED) {
        message.type = Type::Subscribed;
        message.id = event.msg_id;
        message.grant = event.data && event.data_len == 1 ? static_cast<unsigned char>(event.data[0]) : -1;
        message.ok = message.grant >= 0 && message.grant <= 2 &&
                     (!event.error_handle || event.error_handle->error_type != MQTT_ERROR_TYPE_SUBSCRIBE_FAILED);
    } else if (event_id == MQTT_EVENT_PUBLISHED) {
        message.type = Type::Published;
        message.id = event.msg_id;
        portENTER_CRITICAL(&ctx.lock);
        const bool waiting = ctx.waiting_ack;
        portEXIT_CRITICAL(&ctx.lock);
        if (waiting && xQueueSend(ctx.ack_queue, &event.msg_id, 0) != pdTRUE) {
            portENTER_CRITICAL(&ctx.lock);
            ctx.overflow = true;
            portEXIT_CRITICAL(&ctx.lock);
        }
    } else if (event_id == MQTT_EVENT_DATA) {
        if (ctx.management_assembling &&
            (event.current_data_offset != 0 || !event.topic || event.topic_len <= 0)) {
            const auto operation = ctx.management_operation;
            const auto result = ctx.management_buffer.append(event.total_data_len, event.current_data_offset,
                                                             event.data, event.data_len);
            if (result != decltype(ctx.management_buffer)::Result::More) {
                ctx.management_assembling = false;
                if (result == decltype(ctx.management_buffer)::Result::Invalid) {
                    release_management(ctx);
                    reject(ctx, operation, Reject::Invalid);
                } else if (xQueueSend(ctx.management_queue, &operation, 0) != pdTRUE) {
                    release_management(ctx);
                    reject(ctx, operation, Reject::Busy);
                }
            }
            return;
        }
        if (event.current_data_offset == 0) {
            if (ctx.management_assembling) {
                reject(ctx, ctx.management_operation, Reject::Invalid);
                ctx.management_assembling = false;
                ctx.management_buffer.reset();
                release_management(ctx);
            }
            ctx.fragment_valid = false;
            ctx.fragment_received = 0;
            ctx.fragment_total = event.total_data_len;
            if (event.topic && event.topic_len > 0) {
                for (std::size_t i = 0; i < ctx.management.size(); ++i) {
                    if (ctx.management[i].size() != static_cast<std::size_t>(event.topic_len) ||
                        std::memcmp(ctx.management[i].data(), event.topic, event.topic_len) != 0) continue;
                    const auto operation = static_cast<Operation>(i);
                    portENTER_CRITICAL(&ctx.lock);
                    const bool busy = ctx.management_busy;
                    if (!busy) ctx.management_busy = true;
                    portEXIT_CRITICAL(&ctx.lock);
                    if (busy) { reject(ctx, operation, Reject::Busy); return; }
                    if (event.retain) { release_management(ctx); reject(ctx, operation, Reject::Retained); return; }
                    ctx.management_operation = operation;
                    const std::size_t limit = operation == Operation::Request ? 1024 :
                                              operation == Operation::Get ? 0 : app_config::kMaxJsonBytes;
                    const auto result = ctx.management_buffer.begin(event.total_data_len, limit, event.data, event.data_len);
                    if (result == decltype(ctx.management_buffer)::Result::Invalid) {
                        release_management(ctx);
                        reject(ctx, operation, Reject::Invalid);
                    } else if (result == decltype(ctx.management_buffer)::Result::Complete) {
                        if (xQueueSend(ctx.management_queue, &operation, 0) != pdTRUE) {
                            release_management(ctx);
                            reject(ctx, operation, Reject::Busy);
                        }
                    } else ctx.management_assembling = true;
                    return;
                }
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

std::string json_error(const std::string &reason)
{
    std::string output = "{\"success\":false,\"error\":\"";
    constexpr char hex[] = "0123456789abcdef";
    const std::string_view safe_reason = reason.size() > 256 ? "configuration rejected" : std::string_view(reason);
    for (unsigned char c : safe_reason) {
        if (c == '"' || c == '\\') { output += '\\'; output += static_cast<char>(c); }
        else if (c < 0x20 || c >= 0x80) {
            output += "\\u00";
            output += hex[c >> 4];
            output += hex[c & 15];
        } else output += static_cast<char>(c);
    }
    return output + "\"}";
}

void management_run(void *)
{
    auto &ctx = context;
    for (;;) {
        Operation operation;
        if (xQueueReceive(ctx.management_queue, &operation, portMAX_DELAY) != pdTRUE) continue;
        const std::string_view input(ctx.management_buffer.data(), ctx.management_buffer.size());
        std::string response;
        const std::string *topic = &ctx.config_result;
        bool reboot = false;
        if (operation == Operation::Request) {
            topic = &ctx.response;
            const auto result = local_console::shared_command(input);
            response = result.response;
            reboot = result.reboot;
            if (response.compare(0, 2, "OK") == 0 || response.find("\nOK") != std::string::npos)
                ESP_LOGI("CMD", "remote %s: OK", result.name);
            else report_error("remote command rejected");
        } else if (!ctx.store) {
            response = json_error("configuration storage unavailable");
            report_error("configuration storage unavailable");
        } else if (operation == Operation::Get) {
            const auto result = ctx.store->read_stored();
            if (result.ok) {
                response = result.json;
                topic = &ctx.config_topic;
                ESP_LOGI("CFG", "stored configuration retrieved");
            } else {
                response = json_error(result.reason);
                report_error("stored configuration unavailable");
            }
        } else {
            const auto result = ctx.store->save(input);
            if (result.status == config_store::SaveStatus::Saved || result.status == config_store::SaveStatus::Unchanged) {
                response = "{\"success\":true,\"reboot_required\":true}";
                ESP_LOGI("CFG", "configuration validated; reboot required");
            } else {
                response = json_error(result.message);
                report_error("configuration rejected or not saved");
            }
        }
        if (reboot) {
            if (xQueueReset(ctx.ack_queue) != pdPASS) report_error("ack queue reset failed");
            set_flag(&Context::waiting_ack, true);
        }
        const int id = esp_mqtt_client_enqueue(ctx.client, topic->c_str(), response.data(),
                                               static_cast<int>(response.size()), 2, 0, true);
        if (id < 0) report_error("management response enqueue failed");
        if (reboot) {
            const TickType_t started = xTaskGetTickCount();
            while (id >= 0) {
                const TickType_t elapsed = xTaskGetTickCount() - started;
                if (elapsed >= reboot_ack_timeout) break;
                int ack;
                const TickType_t remaining = reboot_ack_timeout - elapsed;
                if (xQueueReceive(ctx.ack_queue, &ack, remaining) != pdTRUE || ack == id) break;
            }
            set_flag(&Context::waiting_ack, false);
            shutdown();
            esp_restart();
        }
        release_management(ctx);
    }
}

void run(void *)
{
    auto &ctx = context;
    mqtt_logic::Publications publications(ctx.config);
    std::array<TickType_t, app_config::kPinCount> sent_at{};
    bool started = false, connected = false, ready = false;
    int subscribe_id = -1, online_id = -1, offline_id = -1;
    std::size_t next_output = 0;
    std::size_t next_management = 0;
    int requested_qos = 1;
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
            set_flag(&Context::ready, false);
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
                set_flag(&Context::ready, false);
                next_output = 0;
                next_management = 0;
                subscribe_id = -1;
                online_id = -1;
                publications.reconnect();
                ESP_LOGI("MQTT", "connected");
            } else if (message.type == Type::Disconnected) {
                connected = ready = false;
                set_flag(&Context::ready, false);
                recycle = true;
                ESP_LOGW("MQTT", "disconnected");
            } else if (message.type == Type::Subscribed && connected && message.id == subscribe_id) {
                if (!message.ok) {
                    report_error("subscription rejected");
                    recycle = true;
                } else {
                    if (message.grant < requested_qos) ESP_LOGW("MQTT", "broker downgraded subscription QoS from %d to %d", requested_qos, message.grant);
                    subscribe_id = -1;
                }
            } else if (message.type == Type::Published) {
                publications.acknowledged(message.id);
                if (message.id == online_id && connected) {
                    online_id = -1;
                    ready = true;
                    set_flag(&Context::ready, true);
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
            } else if (message.type == Type::Reject && connected && !flag(&Context::shutdown)) {
                const char *reason = message.rejection == Reject::Busy ? "busy" :
                                     message.rejection == Reject::Retained ? "retained request rejected" : "invalid message";
                const std::string text = message.operation == Operation::Request ? std::string("ERROR ") + reason : json_error(reason);
                const auto &topic = message.operation == Operation::Request ? ctx.response : ctx.config_result;
                if (esp_mqtt_client_enqueue(ctx.client, topic.c_str(), text.data(), static_cast<int>(text.size()), 2, 0, true) < 0)
                    report_error("management rejection enqueue failed");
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
                requested_qos = 1;
                subscribe_id = esp_mqtt_client_subscribe_single(ctx.client, ctx.topics[next_output++].c_str(), 1);
                subscribe_at = xTaskGetTickCount();
                if (subscribe_id < 0) { report_error("subscription failed"); recycle = true; }
                continue;
            }
            if (next_management < ctx.management.size()) {
                requested_qos = 2;
                subscribe_id = esp_mqtt_client_subscribe_single(ctx.client, ctx.management[next_management++].c_str(), 2);
                subscribe_at = xTaskGetTickCount();
                if (subscribe_id < 0) { report_error("management subscription failed"); recycle = true; }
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
        portENTER_CRITICAL(&ctx.lock);
        const bool flush_requested = ctx.flush;
        ctx.flush = false;
        portEXIT_CRITICAL(&ctx.lock);
        if (flush_requested) publications.flush_all();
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

esp_err_t start(const app_config::Configuration &config, acquisition::IoManager &io, const mqtt_settings::Settings &settings,
                config_store::ConfigStore *store)
{
    auto &ctx = context;
    if (ctx.task || !mqtt_settings::valid(settings)) return ESP_ERR_INVALID_ARG;
    ctx.config = config;
    ctx.io = &io;
    ctx.store = store;
    ctx.settings = settings;
    const std::string prefix = settings.base_path + "/iodev/" + settings.station + "/";
    ctx.availability = prefix + "availability";
    ctx.management = {prefix + "request", prefix + "config/get", prefix + "config/set"};
    ctx.response = prefix + "response";
    ctx.config_topic = prefix + "config";
    ctx.config_result = prefix + "config/result";
    for (std::size_t i = 0; i < app_config::kPinCount; ++i)
        if (config.pins[i].used) ctx.topics[i] = prefix + config.pins[i].name;
    ctx.queue = xQueueCreate(queue_capacity, sizeof(Message));
    if (!ctx.queue) return ESP_ERR_NO_MEM;
    ctx.management_queue = xQueueCreate(1, sizeof(Operation));
    ctx.ack_queue = xQueueCreate(queue_capacity, sizeof(int));
    if (!ctx.management_queue || !ctx.ack_queue) {
        if (ctx.management_queue) vQueueDelete(ctx.management_queue);
        if (ctx.ack_queue) vQueueDelete(ctx.ack_queue);
        vQueueDelete(ctx.queue);
        ctx.queue = ctx.management_queue = ctx.ack_queue = nullptr;
        return ESP_ERR_NO_MEM;
    }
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
    mqtt.outbox.limit = outbox_limit;
    // The pinned client logs the complete URI on parse errors.
    esp_log_level_set("mqtt_client", ESP_LOG_NONE);
    ctx.client = esp_mqtt_client_init(&mqtt);
    if (!ctx.client) {
        vQueueDelete(ctx.ack_queue); vQueueDelete(ctx.management_queue); vQueueDelete(ctx.queue);
        ctx.queue = ctx.management_queue = ctx.ack_queue = nullptr;
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_mqtt_client_register_event(ctx.client, MQTT_EVENT_ANY, event_handler, &ctx);
    TaskHandle_t management_task = nullptr;
    if (err == ESP_OK && xTaskCreate(management_run, "mqtt_management", 16384, nullptr, 3, &management_task) != pdPASS) err = ESP_ERR_NO_MEM;
    if (err == ESP_OK && xTaskCreate(run, "mqtt_io", 8192, nullptr, 3, &ctx.task) != pdPASS) err = ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        if (management_task) vTaskDelete(management_task);
        const esp_err_t cleanup = esp_mqtt_client_destroy(ctx.client);
        if (cleanup != ESP_OK) ESP_LOGE("MQTT", "client cleanup failed");
        ctx.client = nullptr;
        vQueueDelete(ctx.queue);
        vQueueDelete(ctx.management_queue);
        vQueueDelete(ctx.ack_queue);
        ctx.queue = nullptr;
        ctx.management_queue = ctx.ack_queue = nullptr;
    }
    return err;
}

bool flush_all()
{
    portENTER_CRITICAL(&context.lock);
    const bool ready = context.ready && !context.shutdown;
    if (ready) context.flush = true;
    portEXIT_CRITICAL(&context.lock);
    return ready;
}

void shutdown()
{
    if (!context.task) return;
    set_flag(&Context::shutdown, true);
    for (unsigned i = 0; i < 20 && !flag(&Context::shutdown_done); ++i) vTaskDelay(pdMS_TO_TICKS(50));
}
}

#include "unity.h"
#include "../main/mqtt_transport.hpp"
#include "../main/mqtt_settings.hpp"
#include "../main/local_console.hpp"
#include "../main/wifi_lifecycle.hpp"
#include "io_manager.hpp"
#include "mqtt_client.h"
#include "freertos/queue.h"

#include <cstring>
#include <deque>
#include <string>
#include <vector>

namespace {
struct End {};
struct Publish { std::string topic, value; int qos, retain; };
std::vector<Publish> published;
struct Queue {
    std::size_t item_size;
    std::deque<std::vector<unsigned char>> items;
};
TaskFunction_t worker, management_worker;
QueueHandle_t management_queue;
esp_event_handler_t handler;
void *handler_arg;
TickType_t ticks;
int next_id = 100;
int starts, stops, subscribed, received_outputs, loops;
uint16_t adc_value = 0;
int snapshots;
bool changed, disconnected, early_adc;
bool restarted;
bool suppress_reboot_ack;
bool inject_rejections;
esp_mqtt_client_config_t client_config{};
class FakeStorage : public config_store::Storage {
public:
    std::string stored, pending;
    ReadResult read(std::string &out, std::size_t) override {
        if (stored.empty()) return {ReadStatus::NotFound, 0};
        out = stored; return {ReadStatus::Ok, 0};
    }
    int write(std::string_view value) override { pending.assign(value); return 0; }
    int commit() override { stored = pending; return 0; }
};
void event(int id, esp_mqtt_event_t &e) { handler(handler_arg, nullptr, id, &e); }
void command(const char *payload)
{
    char topic[] = "home/iodev/node/out";
    esp_mqtt_event_t e{};
    e.topic = topic; e.topic_len = static_cast<int>(std::strlen(topic));
    e.data = const_cast<char *>(payload); e.data_len = 1; e.total_data_len = static_cast<int>(std::strlen(payload));
    event(MQTT_EVENT_DATA, e);
    if (e.total_data_len == 2) {
        e.topic = nullptr; e.topic_len = 0; e.data = const_cast<char *>(payload + 1);
        e.current_data_offset = 1;
        event(MQTT_EVENT_DATA, e);
    }
}
void management(const char *suffix, const std::string &payload, bool retained = false, std::size_t split = 0)
{
    std::string topic = std::string("home/iodev/node/") + suffix;
    esp_mqtt_event_t e{};
    e.topic = topic.data(); e.topic_len = static_cast<int>(topic.size());
    e.total_data_len = static_cast<int>(payload.size());
    e.data = const_cast<char *>(payload.data());
    e.data_len = static_cast<int>(split ? split : payload.size());
    e.retain = retained;
    event(MQTT_EVENT_DATA, e);
    if (split) {
        e.topic = nullptr; e.topic_len = 0;
        e.current_data_offset = static_cast<int>(split);
        e.data = const_cast<char *>(payload.data() + split);
        e.data_len = static_cast<int>(payload.size() - split);
        event(MQTT_EVENT_DATA, e);
    }
}
void run_management()
{
    loops = 0;
    try { management_worker(nullptr); } catch (const End &) {}
}
}

void fake_log(const char *, const char *, ...) {}
void esp_log_level_set(const char *, int) {}
[[noreturn]] void esp_restart() { restarted = true; throw End{}; }
void vTaskDelete(TaskHandle_t) {}
local_console::CommandResult local_console::shared_command(std::string_view input) { return {"OK", input == "reboot"}; }
esp_err_t esp_crt_bundle_attach(void *) { return ESP_OK; }
bool wifi_lifecycle::has_ip() { return true; }
bool mqtt_settings::valid(const Settings &) { return true; }
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t *c) { client_config = *c; return &client_config; }
esp_err_t esp_mqtt_client_register_event(esp_mqtt_client_handle_t, esp_mqtt_event_id_t, esp_event_handler_t h, void *arg)
{ handler = h; handler_arg = arg; return ESP_OK; }
esp_err_t esp_mqtt_client_start(esp_mqtt_client_handle_t)
{
    ++starts; esp_mqtt_event_t e{}; event(MQTT_EVENT_CONNECTED, e); return ESP_OK;
}
esp_err_t esp_mqtt_client_stop(esp_mqtt_client_handle_t) { ++stops; return ESP_OK; }
esp_err_t esp_mqtt_client_destroy(esp_mqtt_client_handle_t) { return ESP_OK; }
esp_err_t esp_mqtt_client_disconnect(esp_mqtt_client_handle_t) { return ESP_OK; }
int esp_mqtt_client_subscribe_single(esp_mqtt_client_handle_t, const char *topic, int qos)
{
    if (qos == 1) TEST_ASSERT_EQUAL_STRING("home/iodev/node/out", topic);
    else {
        TEST_ASSERT_EQUAL_INT(2, qos);
        TEST_ASSERT_TRUE(std::string(topic) == "home/iodev/node/request" ||
                         std::string(topic) == "home/iodev/node/config/get" ||
                         std::string(topic) == "home/iodev/node/config/set");
    }
    ++subscribed;
    const int id = ++next_id;
    char result = static_cast<char>(qos);
    esp_mqtt_event_t e{}; e.msg_id = id; e.data = &result; e.data_len = 1;
    event(MQTT_EVENT_SUBSCRIBED, e);
    if (subscribed == 1) { command("01"); command("2"); }
    if (qos == 2 && inject_rejections) {
        inject_rejections = false;
        management("config/set", "invalid", true);
        management("config/set", std::string(8193, 'x'));
        management("config/get", "");
        management("request", "reboot");
    }
    return id;
}
int esp_mqtt_client_enqueue(esp_mqtt_client_handle_t, const char *topic, const char *data, int len, int qos, int retain, bool)
{
    published.push_back({topic, std::string(data, len), qos, retain});
    const int id = ++next_id;
    if (published.back().topic == "home/iodev/node/adc" && published.back().value == "0") adc_value = 4;
    if (published.back().topic == "home/iodev/node/adc" && published.back().value == "4") {
        adc_value = 9;
        changed = true;
    }
    if (published.back().topic == "home/iodev/node/adc" && published.back().value == "9" && !disconnected) {
        disconnected = true; adc_value = 25;
        esp_mqtt_event_t e{}; event(MQTT_EVENT_DISCONNECTED, e);
    } else if (!(suppress_reboot_ack && published.back().topic == "home/iodev/node/response" &&
                 published.back().value == "OK")) {
        esp_mqtt_event_t e{}; e.msg_id = id; event(MQTT_EVENT_PUBLISHED, e);
    }
    return id;
}
int esp_mqtt_client_publish(esp_mqtt_client_handle_t, const char *, const char *, int, int, int) { return ++next_id; }
int esp_mqtt_client_get_outbox_size(esp_mqtt_client_handle_t) { return 0; }
int xTaskCreate(TaskFunction_t fn, const char *name, uint32_t, void *, unsigned, TaskHandle_t *out) {
    if (std::strcmp(name, "mqtt_management") == 0) management_worker = fn;
    else worker = fn;
    *out = &ticks; return pdPASS;
}
TickType_t xTaskGetTickCount() { return ticks; }
void vTaskDelay(TickType_t delay) { ticks += delay; }
QueueHandle_t xQueueCreate(unsigned capacity, std::size_t size) {
    auto *queue = new Queue{size, {}};
    if (capacity == 1) management_queue = queue;
    return queue;
}
int xQueueSend(QueueHandle_t handle, const void *item, TickType_t)
{
    auto &queue = *static_cast<Queue *>(handle);
    const auto *p = static_cast<const unsigned char *>(item);
    queue.items.emplace_back(p, p + queue.item_size);
    return pdTRUE;
}
int xQueueReceive(QueueHandle_t handle, void *item, TickType_t delay)
{
    auto &queue = *static_cast<Queue *>(handle);
    if (handle == management_queue && queue.items.empty()) throw End{};
    if (++loops > 150) throw End{};
    if (queue.items.empty()) { ticks += delay; return 0; }
    std::memcpy(item, queue.items.front().data(), queue.item_size);
    queue.items.pop_front();
    return pdTRUE;
}
int xQueueReset(QueueHandle_t handle) { static_cast<Queue *>(handle)->items.clear(); return pdPASS; }
void vQueueDelete(QueueHandle_t handle) { delete static_cast<Queue *>(handle); }
acquisition::Snapshot acquisition::Acquisition::snapshot()
{
    acquisition::Snapshot s{};
    ++snapshots;
    if (snapshots <= 3) {
        for (const auto &p : published) if (p.topic == "home/iodev/node/adc") early_adc = true;
    } else {
        s.valid |= uint32_t{1};
    }
    s.valid |= uint32_t{1} << 2;
    s.values[0] = adc_value;
    return s;
}
esp_err_t acquisition::IoManager::write(std::size_t pin, uint32_t value)
{
    if (pin != 1 || value > 1) return ESP_ERR_INVALID_ARG;
    ++received_outputs;
    return ESP_OK;
}
extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_integrated_session()
{
    app_config::Configuration config;
    config.pins[0].used = true; config.pins[0].function = board::Function::Adc;
    config.pins[0].threshold = 10;
    std::strcpy(config.pins[0].name, "adc");
    config.pins[1].used = true; config.pins[1].function = board::Function::DigitalOutput;
    std::strcpy(config.pins[1].name, "out");
    config.pins[2].used = true; config.pins[2].function = board::Function::DigitalInput;
    std::strcpy(config.pins[2].name, "in");
    config.pins[3].used = true; config.pins[3].function = board::Function::Adc;
    std::strcpy(config.pins[3].name, "unready");
    io_driver::Digital digital;
    io_driver::Pwm pwm;
    io_driver::Adc adc;
    acquisition::Acquisition inputs(digital, adc);
    acquisition::IoManager io(digital, pwm, inputs);
    mqtt_settings::Settings settings;
    settings.uri = "mqtt://broker"; settings.base_path = "home"; settings.station = "node";
    FakeStorage storage;
    config_store::ConfigStore store(storage);
    TEST_ASSERT_EQUAL_INT(ESP_OK, mqtt_transport::start(config, io, settings, &store));
    TEST_ASSERT_EQUAL_INT(30, client_config.session.keepalive);
    TEST_ASSERT_EQUAL_INT(1, client_config.session.last_will.qos);
    TEST_ASSERT_EQUAL_INT(1, client_config.session.last_will.retain);
    TEST_ASSERT_EQUAL_STRING("0", client_config.session.last_will.msg);
    TEST_ASSERT_FALSE(client_config.session.disable_clean_session);
    TEST_ASSERT_FALSE(client_config.network.disable_auto_reconnect);
    TEST_ASSERT_TRUE(client_config.outbox.limit > 0);
    try { worker(nullptr); } catch (const End &) {}
    TEST_ASSERT_TRUE(changed);
    TEST_ASSERT_TRUE(disconnected);
    TEST_ASSERT_TRUE(starts >= 2);
    TEST_ASSERT_TRUE(stops >= 1);
    TEST_ASSERT_TRUE(subscribed >= 2);
    TEST_ASSERT_EQUAL_INT(1, received_outputs);
    TEST_ASSERT_TRUE(published.size() >= 5);
    TEST_ASSERT_EQUAL_STRING("home/iodev/node/availability", published[0].topic.c_str());
    TEST_ASSERT_EQUAL_STRING("1", published[0].value.c_str());
    bool fresh = false, first_zero = false, digital_before_adc = false;
    for (const auto &p : published) {
        TEST_ASSERT_EQUAL_INT(1, p.qos);
        TEST_ASSERT_EQUAL_INT(1, p.retain);
        TEST_ASSERT_NOT_EQUAL(0, p.topic.compare("home/iodev/node/out"));
        TEST_ASSERT_NOT_EQUAL(0, p.topic.compare("home/iodev/node/unready"));
        if (p.topic == "home/iodev/node/in" && !first_zero) digital_before_adc = true;
        if (p.topic == "home/iodev/node/adc" && !first_zero) {
            TEST_ASSERT_EQUAL_STRING("0", p.value.c_str());
            first_zero = true;
        }
        if (p.topic == "home/iodev/node/adc" && p.value == "25") fresh = true;
    }
    TEST_ASSERT_TRUE(first_zero);
    TEST_ASSERT_TRUE(digital_before_adc);
    TEST_ASSERT_FALSE(early_adc);
    TEST_ASSERT_TRUE(fresh);

    const std::string valid = R"({"version":1,"scan_interval_ms":10,"pins":{"D18":{"function":"digital_input","name":"sensor","debounce_scans":1}}})";
    management("config/set", valid, false, 10);
    run_management();
    TEST_ASSERT_EQUAL_STRING("home/iodev/node/config/result", published.back().topic.c_str());
    TEST_ASSERT_EQUAL_STRING("{\"success\":true,\"reboot_required\":true}", published.back().value.c_str());
    TEST_ASSERT_EQUAL_INT(2, published.back().qos);
    TEST_ASSERT_EQUAL_INT(0, published.back().retain);
    const auto saved = storage.stored;
    TEST_ASSERT_FALSE(saved.empty());
    const auto pin = board::lookup("D18").pin - board::kPins;
    TEST_ASSERT_FALSE(store.active().pins[pin].used);

    management("config/set", "invalid");
    run_management();
    TEST_ASSERT_EQUAL_STRING(saved.c_str(), storage.stored.c_str());
    TEST_ASSERT_NOT_NULL(std::strstr(published.back().value.c_str(), "\"success\":false"));
    management("config/get", "");
    run_management();
    TEST_ASSERT_EQUAL_STRING("home/iodev/node/config", published.back().topic.c_str());
    TEST_ASSERT_EQUAL_STRING(saved.c_str(), published.back().value.c_str());

    inject_rejections = true;
    loops = 0;
    try { worker(nullptr); } catch (const End &) {}
    bool retained_rejected = false, oversized_rejected = false, busy_rejected = false;
    for (const auto &p : published) {
        if (p.topic == "home/iodev/node/config/result" && p.value.find("retained request rejected") != std::string::npos) retained_rejected = true;
        if (p.topic == "home/iodev/node/config/result" && p.value.find("invalid message") != std::string::npos) oversized_rejected = true;
        if (p.topic == "home/iodev/node/response" && p.value == "ERROR busy") busy_rejected = true;
    }
    TEST_ASSERT_TRUE(retained_rejected);
    TEST_ASSERT_TRUE(oversized_rejected);
    TEST_ASSERT_TRUE(busy_rejected);
    TEST_ASSERT_FALSE(restarted);
    TEST_ASSERT_EQUAL_STRING(saved.c_str(), storage.stored.c_str());
    run_management();
    TEST_ASSERT_EQUAL_STRING(saved.c_str(), published.back().value.c_str());

    const TickType_t before_reboot = ticks;
    management("request", "reboot");
    run_management();
    TEST_ASSERT_TRUE(restarted);
    TEST_ASSERT_EQUAL_STRING("home/iodev/node/response", published.back().topic.c_str());
    TEST_ASSERT_EQUAL_STRING("OK", published.back().value.c_str());
    TEST_ASSERT_EQUAL_INT(2, published.back().qos);
    TEST_ASSERT_EQUAL_INT(0, published.back().retain);
    if (suppress_reboot_ack) TEST_ASSERT_TRUE(ticks - before_reboot >= 5000);
    else TEST_ASSERT_TRUE(ticks - before_reboot < 5000);
    config_store::ConfigStore next_boot(storage);
    const auto loaded = next_boot.load();
    TEST_ASSERT_TRUE(loaded.from_store);
    TEST_ASSERT_TRUE(loaded.config.pins[pin].used);
}

int main(int argc, char **argv)
{
    suppress_reboot_ack = argc > 1 && std::strcmp(argv[1], "timeout") == 0;
    UNITY_BEGIN();
    RUN_TEST(test_integrated_session);
    return UNITY_END();
}

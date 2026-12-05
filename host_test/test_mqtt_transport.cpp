#include "unity.h"
#include "../main/mqtt_transport.hpp"
#include "../main/mqtt_settings.hpp"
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
std::deque<std::vector<unsigned char>> queue;
std::size_t queue_item_size;
TaskFunction_t worker;
esp_event_handler_t handler;
void *handler_arg;
TickType_t ticks;
int next_id = 100;
int starts, stops, subscribed, received_outputs, loops;
uint16_t adc_value = 0;
int snapshots;
bool changed, disconnected, early_adc;
esp_mqtt_client_config_t client_config{};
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
}

void fake_log(const char *, const char *, ...) {}
void esp_log_level_set(const char *, int) {}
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
    TEST_ASSERT_EQUAL_STRING("home/iodev/node/out", topic);
    TEST_ASSERT_EQUAL_INT(1, qos);
    ++subscribed;
    const int id = ++next_id;
    char result = 1;
    esp_mqtt_event_t e{}; e.msg_id = id; e.data = &result; e.data_len = 1;
    event(MQTT_EVENT_SUBSCRIBED, e);
    if (subscribed == 1) { command("01"); command("2"); }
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
    } else {
        esp_mqtt_event_t e{}; e.msg_id = id; event(MQTT_EVENT_PUBLISHED, e);
    }
    return id;
}
int esp_mqtt_client_publish(esp_mqtt_client_handle_t, const char *, const char *, int, int, int) { return ++next_id; }
int esp_mqtt_client_get_outbox_size(esp_mqtt_client_handle_t) { return 0; }
int xTaskCreate(TaskFunction_t fn, const char *, uint32_t, void *, unsigned, TaskHandle_t *out) { worker = fn; *out = &ticks; return pdPASS; }
TickType_t xTaskGetTickCount() { return ticks; }
void vTaskDelay(TickType_t delay) { ticks += delay; }
QueueHandle_t xQueueCreate(unsigned, std::size_t size) { queue_item_size = size; return &queue; }
int xQueueSend(QueueHandle_t, const void *item, TickType_t)
{
    const auto *p = static_cast<const unsigned char *>(item);
    queue.emplace_back(p, p + queue_item_size);
    return pdTRUE;
}
int xQueueReceive(QueueHandle_t, void *item, TickType_t delay)
{
    if (++loops > 150) throw End{};
    if (queue.empty()) { ticks += delay; return 0; }
    std::memcpy(item, queue.front().data(), queue_item_size);
    queue.pop_front();
    return pdTRUE;
}
int xQueueReset(QueueHandle_t) { queue.clear(); return pdPASS; }
void vQueueDelete(QueueHandle_t) {}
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
    TEST_ASSERT_EQUAL_INT(ESP_OK, mqtt_transport::start(config, io, settings));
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
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_integrated_session);
    return UNITY_END();
}

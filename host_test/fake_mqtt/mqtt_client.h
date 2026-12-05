#pragma once
#include "esp_event.h"
#include <cstdint>

using esp_mqtt_client_handle_t = void *;
enum esp_mqtt_event_id_t { MQTT_EVENT_ANY = -1, MQTT_EVENT_CONNECTED, MQTT_EVENT_DISCONNECTED, MQTT_EVENT_SUBSCRIBED, MQTT_EVENT_PUBLISHED, MQTT_EVENT_DATA };
enum { MQTT_ERROR_TYPE_SUBSCRIBE_FAILED = 1 };
enum { MQTT_PROTOCOL_V_3_1_1 = 1 };
struct esp_mqtt_error_codes_t { int error_type; };
struct esp_mqtt_event_t {
    char *data;
    int data_len;
    int total_data_len;
    int current_data_offset;
    char *topic;
    int topic_len;
    int msg_id;
    bool retain;
    esp_mqtt_error_codes_t *error_handle;
};
using esp_mqtt_event_handle_t = esp_mqtt_event_t *;
struct esp_mqtt_client_config_t {
    struct { struct { const char *uri; } address; struct { esp_err_t (*crt_bundle_attach)(void *); } verification; } broker;
    struct { const char *username; struct { const char *password; } authentication; } credentials;
    struct { struct { const char *topic; const char *msg; int msg_len; int qos; int retain; } last_will;
             int keepalive; bool disable_clean_session; int protocol_ver; } session;
    struct { bool disable_auto_reconnect; int reconnect_timeout_ms; int timeout_ms; } network;
    struct { uint64_t limit; } outbox;
};
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t *);
esp_err_t esp_mqtt_client_register_event(esp_mqtt_client_handle_t, esp_mqtt_event_id_t, esp_event_handler_t, void *);
esp_err_t esp_mqtt_client_start(esp_mqtt_client_handle_t);
esp_err_t esp_mqtt_client_stop(esp_mqtt_client_handle_t);
esp_err_t esp_mqtt_client_destroy(esp_mqtt_client_handle_t);
esp_err_t esp_mqtt_client_disconnect(esp_mqtt_client_handle_t);
int esp_mqtt_client_subscribe_single(esp_mqtt_client_handle_t, const char *, int);
int esp_mqtt_client_enqueue(esp_mqtt_client_handle_t, const char *, const char *, int, int, int, bool);
int esp_mqtt_client_publish(esp_mqtt_client_handle_t, const char *, const char *, int, int, int);
int esp_mqtt_client_get_outbox_size(esp_mqtt_client_handle_t);

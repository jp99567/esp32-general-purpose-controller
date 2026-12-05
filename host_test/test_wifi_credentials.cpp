#include "unity.h"
#include "../main/wifi_credentials.hpp"
#include "esp_wifi.h"

#include <cstring>
#include <string>

namespace {
wifi_config_t stored{};
esp_err_t read_result = ESP_OK;
esp_err_t write_result = ESP_OK;
int writes = 0;
}

esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t *out)
{
    if (read_result == ESP_OK) *out = stored;
    return read_result;
}

esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t *config)
{
    ++writes;
    if (write_result == ESP_OK) stored = *config;
    return write_result;
}

extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_configuration_and_boundaries()
{
    bool configured = true;
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_credentials::configured(configured));
    TEST_ASSERT_FALSE(configured);
    TEST_ASSERT_FALSE(wifi_credentials::valid("", "12345678"));
    TEST_ASSERT_FALSE(wifi_credentials::valid(std::string(33, 's').c_str(), "12345678"));
    TEST_ASSERT_FALSE(wifi_credentials::valid("ssid", "1234567"));
    TEST_ASSERT_TRUE(wifi_credentials::valid("ssid", ""));
    TEST_ASSERT_TRUE(wifi_credentials::valid(std::string(32, 's').c_str(), std::string(63, 'p').c_str()));
    TEST_ASSERT_TRUE(wifi_credentials::valid("ssid", std::string(64, 'A').c_str()));
    TEST_ASSERT_FALSE(wifi_credentials::valid("ssid", std::string(64, 'z').c_str()));
    TEST_ASSERT_FALSE(wifi_credentials::valid("ssid", std::string(65, 'a').c_str()));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, wifi_credentials::save("", "12345678"));
    TEST_ASSERT_EQUAL_INT(0, writes);
    stored.sta.bssid_set = true;
    stored.sta.channel = 6;
    stored.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    stored.sta.preserved = 42;
    std::memset(stored.sta.password, 'x', sizeof(stored.sta.password));
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_credentials::save("test network", ""));
    TEST_ASSERT_EQUAL_INT(0, stored.sta.password[0]);
    TEST_ASSERT_FALSE(stored.sta.bssid_set);
    TEST_ASSERT_EQUAL_INT(0, stored.sta.channel);
    TEST_ASSERT_EQUAL_INT(WIFI_AUTH_OPEN, stored.sta.threshold.authmode);
    TEST_ASSERT_EQUAL_INT(42, stored.sta.preserved);
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_credentials::configured(configured));
    TEST_ASSERT_TRUE(configured);
    const std::string ssid(32, 's'), psk(64, 'f');
    TEST_ASSERT_EQUAL_INT(ESP_OK, wifi_credentials::save(ssid.c_str(), psk.c_str()));
    TEST_ASSERT_EQUAL_MEMORY(ssid.data(), stored.sta.ssid, ssid.size());
    TEST_ASSERT_EQUAL_MEMORY(psk.data(), stored.sta.password, psk.size());
}

static void test_failures()
{
    const wifi_config_t before = stored;
    const int count = writes;
    read_result = ESP_ERR_INVALID_STATE;
    bool configured = true;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, wifi_credentials::configured(configured));
    TEST_ASSERT_FALSE(configured);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, wifi_credentials::save("new", "12345678"));
    TEST_ASSERT_EQUAL_INT(count, writes);
    read_result = ESP_OK;
    write_result = ESP_ERR_INVALID_STATE;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, wifi_credentials::save("new", "12345678"));
    TEST_ASSERT_EQUAL_MEMORY(&before, &stored, sizeof(stored));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_configuration_and_boundaries);
    RUN_TEST(test_failures);
    return UNITY_END();
}

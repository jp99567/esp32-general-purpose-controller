#include "unity.h"
#include "../main/mqtt_settings.hpp"
#include "../main/console_line.hpp"

#include <string>

namespace {
class FakeStorage : public config_store::Storage {
public:
    std::string bytes;
    int writes = 0;
    int commits = 0;
    int write_error = 0;
    int commit_error = 0;
    ReadResult read(std::string &out, std::size_t max) override
    {
        if (bytes.empty()) return {ReadStatus::NotFound, 0};
        if (bytes.size() > max) return {ReadStatus::TooLarge, 0};
        out = bytes;
        return {ReadStatus::Ok, 0};
    }
    int write(std::string_view input) override { ++writes; if (write_error) return write_error; bytes = input; return 0; }
    int commit() override { ++commits; return commit_error; }
};

mqtt_settings::Settings example()
{
    return {"mqtt://example:1883", "user", "private", "home/floor_1", "station-1"};
}
}

extern "C" void setUp() {}
extern "C" void tearDown() {}

static void test_settings_validation_and_storage()
{
    auto settings = example();
    TEST_ASSERT_TRUE(mqtt_settings::valid(settings));
    FakeStorage storage;
    TEST_ASSERT_TRUE(mqtt_settings::save(storage, settings));
    TEST_ASSERT_EQUAL_INT(1, storage.commits);
    mqtt_settings::Settings loaded;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(config_store::Storage::ReadStatus::Ok), static_cast<int>(mqtt_settings::load(storage, loaded).status));
    TEST_ASSERT_EQUAL_STRING(settings.password.c_str(), loaded.password.c_str());
    TEST_ASSERT_EQUAL_STRING(settings.uri.c_str(), loaded.uri.c_str());
    settings.base_path = "home//floor";
    TEST_ASSERT_FALSE(mqtt_settings::save(storage, settings));
    TEST_ASSERT_EQUAL_INT(1, storage.writes);
    settings = example(); settings.station = "bad name";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings = example(); settings.base_path = "/home";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings = example(); settings.base_path = "home/";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings = example(); settings.uri = "not-a-uri";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings.uri = "mqtt:///path";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings.uri = "mqtt://broker:65536";
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings.uri = "mqtt://[::1]:1883";
    TEST_ASSERT_TRUE(mqtt_settings::valid(settings));
    settings = example(); settings.base_path = std::string(33, 'a');
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings = example(); settings.password = std::string(129, 'x');
    TEST_ASSERT_FALSE(mqtt_settings::valid(settings));
    settings = example(); storage.write_error = 1;
    TEST_ASSERT_FALSE(mqtt_settings::save(storage, settings));
    TEST_ASSERT_EQUAL_INT(1, storage.commits);
    storage.write_error = 0; storage.commit_error = 1;
    TEST_ASSERT_FALSE(mqtt_settings::save(storage, settings));
    TEST_ASSERT_FALSE(mqtt_settings::decode("M1", loaded));
}

static void test_line_limits_and_syntax()
{
    local_console::Line line;
    for (size_t i = 0; i < 1024; ++i) TEST_ASSERT_EQUAL_INT(static_cast<int>(local_console::Line::Result::More), static_cast<int>(line.push('a')));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(local_console::Line::Result::Ready), static_cast<int>(line.push('\r')));
    TEST_ASSERT_EQUAL_UINT(1024, std::string(line.text()).size());
    line.clear();
    TEST_ASSERT_EQUAL_INT(static_cast<int>(local_console::Line::Result::More), static_cast<int>(line.push('\n')));
    for (size_t i = 0; i < 1025; ++i) line.push('b');
    TEST_ASSERT_EQUAL_INT(static_cast<int>(local_console::Line::Result::Invalid), static_cast<int>(line.push('\n')));
    line.clear();
    line.push('a'); line.push(0); line.push('b');
    TEST_ASSERT_EQUAL_INT(static_cast<int>(local_console::Line::Result::Invalid), static_cast<int>(line.push('\n')));
    TEST_ASSERT_TRUE(local_console::valid_syntax("mqtt_set --password \"a b\""));
    TEST_ASSERT_FALSE(local_console::valid_syntax("mqtt_set --password \"unterminated"));
    TEST_ASSERT_FALSE(local_console::valid_syntax("mqtt_set --password broken\\q"));
    TEST_ASSERT_FALSE(local_console::valid_syntax("\"x\"trailing"));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_settings_validation_and_storage);
    RUN_TEST(test_line_limits_and_syntax);
    return UNITY_END();
}

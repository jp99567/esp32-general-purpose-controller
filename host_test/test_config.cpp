#include "unity.h"

#include "app_config.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

using app_config::ParseResult;
using app_config::parse;

// Tracks the largest single allocation made through operator new (for the "no allocation before the size check" test).
static std::size_t g_max_alloc = 0;
void *operator new(std::size_t size)
{
    if (size > g_max_alloc) {
        g_max_alloc = size;
    }
    if (void *p = std::malloc(size ? size : 1)) {
        return p;
    }
    std::abort();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

std::string doc(const std::string &pins, const std::string &interval = "10", const std::string &version = "1",
                const std::string &pwm = "")
{
    return "{\"version\":" + version + ",\"scan_interval_ms\":" + interval +
           (pwm.empty() ? "" : ",\"pwm\":" + pwm) + ",\"pins\":{" + pins + "}}";
}

std::string pin(const std::string &label, const std::string &object) { return "\"" + label + "\":" + object; }

// Minimal valid pin objects per function (name "n" unless given).
std::string adc_obj(const std::string &name = "n") { return "{\"function\":\"adc\",\"name\":\"" + name + "\",\"median_length\":3,\"average_length\":2}"; }
std::string din_obj(const std::string &name = "n") { return "{\"function\":\"digital_input\",\"name\":\"" + name + "\",\"debounce_scans\":2}"; }
std::string dout_obj(const std::string &name = "n") { return "{\"function\":\"digital_output\",\"name\":\"" + name + "\"}"; }
std::string pwm_obj(const std::string &name = "n") { return "{\"function\":\"pwm\",\"name\":\"" + name + "\"}"; }

void expect_ok(const std::string &json, const char *what)
{
    const ParseResult r = parse(json);
    TEST_ASSERT_TRUE_MESSAGE(r.ok, (std::string(what) + ": " + r.error).c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.error.empty(), what);
    TEST_ASSERT_FALSE_MESSAGE(r.normalized.empty(), what);
}

void expect_error(const std::string &json, const char *contains)
{
    const ParseResult r = parse(json);
    TEST_ASSERT_FALSE_MESSAGE(r.ok, (std::string("must be rejected: ") + json.substr(0, 150)).c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.normalized.empty(), "no normalized text on error");
    TEST_ASSERT_TRUE_MESSAGE(r.error.find(contains) != std::string::npos,
                             (std::string("error '") + r.error + "' should contain '" + contains + "'").c_str());
}

uint32_t interval_of(const std::string &interval)
{
    const ParseResult r = parse(doc("", interval));
    TEST_ASSERT_TRUE_MESSAGE(r.ok, (interval + ": " + r.error).c_str());
    return r.config.scan_interval_ms;
}

// A single pin D34 as ADC with the given numeric fields.
std::string adc_with(const std::string &n, const std::string &m, const std::string &h)
{
    return doc(pin("D34", "{\"function\":\"adc\",\"name\":\"a\",\"median_length\":" + n + ",\"average_length\":" + m + ",\"threshold\":" + h + "}"));
}

const ParseResult &first_pin_check(const ParseResult &r) { return r; }

}  // namespace

static_assert(*app_config::round_scan_interval_ms(7) == 10);
static_assert(*app_config::round_scan_interval_ms(2147483640) == 2147483640u);
static_assert(!app_config::round_scan_interval_ms(2147483641));
static_assert(app_config::scan_interval_ticks(20) == 2);

static void test_plan_example_is_accepted_and_normalized_deterministically(void)
{
    const char *example = R"({
  "version": 1,
  "scan_interval_ms": 10,
  "pwm": {"frequency_hz": 1000, "resolution_bits": 10},
  "pins": {
    "D34": {"function": "adc", "name": "adc1", "median_length": 5, "average_length": 10, "threshold": 0},
    "D35": {"function": "adc", "name": "adc2", "median_length": 3, "average_length": 4, "threshold": 5},
    "D18": {"function": "digital_input", "name": "digin0", "debounce_scans": 3, "pull": "none"},
    "D19": {"function": "digital_output", "name": "digout0", "initial_value": 0},
    "D25": {"function": "pwm", "name": "pwm0", "initial_value": 0}
  }
})";
    const std::string expected =
        R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{)"
        R"("D18":{"function":"digital_input","name":"digin0","debounce_scans":3,"pull":"none"},)"
        R"("D19":{"function":"digital_output","name":"digout0","initial_value":0},)"
        R"("D25":{"function":"pwm","name":"pwm0","initial_value":0},)"
        R"("D35":{"function":"adc","name":"adc2","median_length":3,"average_length":4,"threshold":5,"attenuation":"12db"},)"
        R"("D34":{"function":"adc","name":"adc1","median_length":5,"average_length":10,"threshold":0,"attenuation":"12db"}}})";
    const ParseResult r = parse(example);
    TEST_ASSERT_TRUE_MESSAGE(r.ok, r.error.c_str());
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), r.normalized.c_str());
    // Same input, same bytes; idempotent; independent of the key order in the input.
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), parse(example).normalized.c_str());
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), parse(r.normalized).normalized.c_str());
    const std::string shuffled =
        R"({"pins":{"D25":{"name":"pwm0","function":"pwm","initial_value":0},)"
        R"("D19":{"initial_value":0,"name":"digout0","function":"digital_output"},)"
        R"("D34":{"threshold":0,"average_length":10,"median_length":5,"name":"adc1","function":"adc"},)"
        R"("D18":{"pull":"none","debounce_scans":3,"name":"digin0","function":"digital_input"},)"
        R"("D35":{"threshold":5,"average_length":4,"median_length":3,"name":"adc2","function":"adc"}},"pwm":{"resolution_bits":10,"frequency_hz":1000},"scan_interval_ms":10,"version":1})";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), parse(shuffled).normalized.c_str());
}

static void test_empty_pin_map_and_built_in_empty_configuration(void)
{
    const ParseResult r = parse(doc(""));
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{}})", r.normalized.c_str());
    const app_config::Configuration empty = app_config::empty_configuration();
    TEST_ASSERT_EQUAL_UINT32(10u, empty.scan_interval_ms);
    for (const app_config::PinConfig &p : empty.pins) {
        TEST_ASSERT_FALSE(p.used);
    }
    TEST_ASSERT_EQUAL_STRING(r.normalized.c_str(), app_config::serialize(empty)->c_str());
}

static void test_top_level_required_fields_and_types(void)
{
    expect_error(R"({"scan_interval_ms":10,"pins":{}})", "missing version");
    expect_error(R"({"version":1,"pins":{}})", "missing scan_interval_ms");
    expect_error(R"({"version":1,"scan_interval_ms":10})", "missing pins");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":[]})", "pins must be an object");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":null})", "pins must be an object");
    expect_error(R"({"version":"1","scan_interval_ms":10,"pins":{}})", "version must be a number");
    expect_error(R"({"version":true,"scan_interval_ms":10,"pins":{}})", "version must be a number");
    expect_error(doc("", "10", "2"), "unsupported version");
    expect_error(doc("", "10", "0"), "unsupported version");
    expect_error(doc("", "10", "0.9"), "unsupported version");  // reads as 0
    expect_ok(doc("", "10", "1.9"), "version 1.9 reads as 1 (confirmed, C-040)");
    expect_ok(doc("", "10", "1.0"), "1.0");
    expect_ok(doc("", "10", "1e0"), "1e0");
}

static void test_scan_interval_rounds_up_to_10_ms_and_validates_range(void)
{
    TEST_ASSERT_EQUAL_UINT32(10u, interval_of("7"));
    TEST_ASSERT_EQUAL_UINT32(10u, interval_of("10"));
    TEST_ASSERT_EQUAL_UINT32(20u, interval_of("11"));
    TEST_ASSERT_EQUAL_UINT32(20u, interval_of("15"));
    TEST_ASSERT_EQUAL_UINT32(20u, interval_of("20"));
    TEST_ASSERT_EQUAL_UINT32(10u, interval_of("1"));
    TEST_ASSERT_EQUAL_UINT32(10u, interval_of("10.5"));  // cJSON truncates first: reads as 10
    TEST_ASSERT_EQUAL_UINT32(100u, interval_of("1e2"));
    TEST_ASSERT_EQUAL_UINT32(2147483640u, interval_of("2147483640"));
    TEST_ASSERT_EQUAL_UINT32(2147483640u, interval_of("2147483631"));  // rounds up to the maximum
    for (const char *bad : {"0", "-1", "0.9", "-0.5", "2147483641", "2147483642", "2147483643", "2147483644", "2147483645", "2147483646",
                            "2147483647", "2147483648", "1e999", "1e10", "-1e10", "-2147483648", "\"10\"", "true", "null", "[10]", "{}"}) {
        const ParseResult r = parse(doc("", bad));
        TEST_ASSERT_FALSE_MESSAGE(r.ok, bad);
        TEST_ASSERT_TRUE_MESSAGE(r.error.find("scan_interval_ms") != std::string::npos, bad);
    }
    TEST_ASSERT_EQUAL_UINT32(1u, app_config::scan_interval_ticks(10));
    TEST_ASSERT_EQUAL_UINT32(214748364u, app_config::scan_interval_ticks(2147483640u));
    TEST_ASSERT_FALSE(app_config::round_scan_interval_ms(0).has_value());
    TEST_ASSERT_FALSE(app_config::round_scan_interval_ms(-5).has_value());
    TEST_ASSERT_FALSE(app_config::round_scan_interval_ms(4294967306LL).has_value());  // would wrap to 10 in 32 bits
}

static void test_filter_numbers_follow_the_valueint_rules(void)
{
    // N: 254 -> 255, fractions truncated by cJSON, range check on the integer.
    TEST_ASSERT_TRUE(parse(adc_with("254", "1", "0")).normalized.find("\"median_length\":255,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("255.5", "1", "0")).normalized.find("\"median_length\":255,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("1e2", "1", "0")).normalized.find("\"median_length\":101,") != std::string::npos);  // 100 -> 101
    TEST_ASSERT_TRUE(parse(adc_with("1", "1", "0")).normalized.find("\"median_length\":1,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("255", "1", "0")).normalized.find("\"median_length\":255,") != std::string::npos);
    for (const char *bad : {"0", "0.9", "-1", "256", "257", "65537", "1e999", "1e10", "-1e10", "2147483647", "-2147483648", "\"3\"", "true", "null"}) {
        expect_error(adc_with(bad, "1", "0"), "median_length");
    }
    // M
    TEST_ASSERT_TRUE(parse(adc_with("1", "65535.5", "0")).normalized.find("\"average_length\":65535,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("1", "3.9", "0")).normalized.find("\"average_length\":3,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("1", "1", "0")).ok);
    for (const char *bad : {"0", "0.9", "-1", "65536", "65537", "131073", "1e999", "1e10", "-1e10", "2147483647", "-2147483648", "\"2\"", "false"}) {
        expect_error(adc_with("1", bad, "0"), "average_length");
    }
    // H
    TEST_ASSERT_TRUE(parse(adc_with("1", "1", "-0.5")).normalized.find("\"threshold\":0,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("1", "1", "1e2")).normalized.find("\"threshold\":100,") != std::string::npos);
    TEST_ASSERT_TRUE(parse(adc_with("1", "1", "2147483646")).normalized.find("\"threshold\":2147483646,") != std::string::npos);
    for (const char *bad : {"-1", "2147483647", "2147483648", "4294967296", "1e999", "1e10", "-1e10", "-2147483648", "\"5\"", "null"}) {
        expect_error(adc_with("1", "1", bad), "threshold");
    }
}

static void test_structure_complete_document_duplicates_and_unknown_fields(void)
{
    const std::string base = doc("");
    expect_ok("  \n" + base + "\n\t ", "surrounding whitespace");
    expect_error(base + "x", "invalid JSON");
    expect_error(base + " {}", "invalid JSON");
    expect_error(base + base, "invalid JSON");
    expect_error(base.substr(0, base.size() - 1), "invalid JSON");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":{)", "invalid JSON");
    expect_error("", "invalid JSON");
    expect_error("   ", "invalid JSON");
    expect_error("[]", "must be a JSON object");
    expect_error("5", "must be a JSON object");
    expect_error("null", "must be a JSON object");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":{},})", "invalid JSON");
    expect_error(std::string("{\"version\":1,\"scan_interval_ms\":10,\"pins\":{}}") + std::string(1, '\0') + "x", "NUL");

    expect_error(R"({"version":1,"version":1,"scan_interval_ms":10,"pins":{}})", "duplicate key 'version'");
    expect_error(R"({"version":1,"scan_interval_ms":10,"scan_interval_ms":20,"pins":{}})", "duplicate key");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":{},"pins":{}})", "duplicate key 'pins'");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pwm":[],"pins":{}})", "pwm must be an object");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"frequency_hz":2000},"pins":{}})", "duplicate key");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pwm":{"extra":1},"pins":{}})", "unknown field 'extra'");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pwm":{},"pwm":{},"pins":{}})", "duplicate key 'pwm'");
    expect_error(doc(pin("D34", adc_obj("a")) + "," + pin("D34", adc_obj("b"))), "duplicate key 'D34'");
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","name":"b","median_length":3,"average_length":2})")), "duplicate key 'name'");
    expect_error(R"({"version":1,"scan_interval_ms":10,"pins":{},"extra":1})", "unknown field 'extra'");
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","median_length":3,"average_length":2,"extra":1})")), "unknown field 'extra'");
    // Fields that exist for other functions are unknown for this one (P-026 (2)).
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","median_length":3,"average_length":2,"pull":"none"})")), "unknown field 'pull'");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":"a","debounce_scans":2,"threshold":1})")), "unknown field 'threshold'");
    expect_error(doc(pin("D18", R"({"function":"digital_output","name":"a","debounce_scans":2})")), "unknown field 'debounce_scans'");
    expect_error(doc(pin("D18", R"({"function":"pwm","name":"a","median_length":3})")), "unknown field 'median_length'");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":"a","debounce_scans":2,"initial_value":0})")), "unknown field 'initial_value'");
    expect_error(doc(pin("D34", "5")), "pin settings must be an object");
    expect_error(doc(pin("D34", "null")), "pin settings must be an object");
}

static void test_function_field(void)
{
    expect_error(doc(pin("D18", R"({"name":"a","debounce_scans":2})")), "missing function");
    expect_error(doc(pin("D18", R"({"function":3,"name":"a"})")), "function must be a string");
    expect_error(doc(pin("D18", R"({"function":"analog","name":"a"})")), "unknown function 'analog'");
    expect_error(doc(pin("D18", R"({"function":"ADC","name":"a"})")), "unknown function 'ADC'");
    expect_error(doc(pin("D18", R"({"function":"digital input","name":"a"})")), "unknown function <invalid>");
}

static void test_names(void)
{
    const std::string n32(32, 'x');
    expect_ok(doc(pin("D18", din_obj("a"))), "1 character");
    expect_ok(doc(pin("D18", din_obj(n32))), "32 characters");
    expect_ok(doc(pin("D18", din_obj("Aa0_-9"))), "allowed characters");
    expect_error(doc(pin("D18", din_obj(n32 + "x"))), "name must be");
    expect_error(doc(pin("D18", din_obj(""))), "name must be");
    for (const char *bad : {"a b", "a/b", "a+b", "a#b", "a.b", "a:b", "a\\u00e9", "\xc3\xa9", "a\xc3\xa9", "a\\nb", "a$"}) {
        expect_error(doc(pin("D18", din_obj(bad))), "name must be");
    }
    for (const char *reserved : {"availability", "config", "request", "response"}) {
        expect_error(doc(pin("D18", din_obj(reserved))), "reserved name");
    }
    expect_ok(doc(pin("D18", din_obj("Config"))), "case-sensitive: Config is allowed");
    expect_ok(doc(pin("D18", din_obj("Availability"))), "Availability");
    expect_ok(doc(pin("D18", din_obj("requests"))), "requests");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":5,"debounce_scans":2})")), "name must be a string");
    expect_error(doc(pin("D18", R"({"function":"digital_input","debounce_scans":2})")), "missing name");
    // Unique across inputs and outputs.
    expect_error(doc(pin("D18", din_obj("same")) + "," + pin("D19", dout_obj("same"))), "duplicate name 'same'");
    expect_error(doc(pin("D34", adc_obj("same")) + "," + pin("D25", pwm_obj("same"))), "duplicate name");
    expect_ok(doc(pin("D18", din_obj("same")) + "," + pin("D19", dout_obj("Same"))), "case-sensitive uniqueness");
    TEST_ASSERT_TRUE(app_config::is_valid_name_syntax("a"));
    TEST_ASSERT_FALSE(app_config::is_valid_name_syntax(""));
    TEST_ASSERT_FALSE(app_config::is_valid_name_syntax(std::string(33, 'a')));
    TEST_ASSERT_TRUE(app_config::is_reserved_name("config"));
    TEST_ASSERT_FALSE(app_config::is_reserved_name("Config"));
}

static void test_board_rules_give_pin_specific_errors(void)
{
    // Unknown and non-configurable labels.
    for (const char *label : {"D99", "d34", "D34 ", "D0", "GPIO34", "RX2 (16)"}) {
        expect_error(doc(pin(label, adc_obj())), "unknown pin label");
    }
    expect_error(doc(pin("", adc_obj())), "unknown pin label <invalid>");
    for (const char *label : {"3V3", "VIN", "GND", "EN"}) {
        expect_error(doc(pin(label, adc_obj())), (std::string(label) + " is not a configurable pin").c_str());
    }
    // Console pins, every function.
    for (const char *label : {"RX0", "TX0"}) {
        for (const std::string &obj : {adc_obj(), din_obj(), dout_obj(), pwm_obj()}) {
            expect_error(doc(pin(label, obj)), (std::string(label) + " is reserved for the UART0 console").c_str());
        }
    }
    // Reserved boot-strapping pins, every function: the error names the pin.
    for (const char *label : {"D2", "D5", "D12", "D15"}) {
        for (const std::string &obj : {adc_obj(), din_obj(), dout_obj(), pwm_obj()}) {
            expect_error(doc(pin(label, obj)), (std::string(label) + " is a reserved boot-strapping pin").c_str());
        }
    }
    // D4: allowed except for ADC (ADC2).
    expect_ok(doc(pin("D4", din_obj())), "D4 digital input");
    expect_ok(doc(pin("D4", dout_obj())), "D4 digital output");
    expect_ok(doc(pin("D4", pwm_obj())), "D4 pwm");
    expect_error(doc(pin("D4", adc_obj())), "D4 is an ADC2 pin");
    expect_error(doc(pin("D13", adc_obj())), "D13 is an ADC2 pin");
    expect_error(doc(pin("D18", adc_obj())), "D18 has no ADC1 channel");
    // Input-only pins.
    expect_error(doc(pin("D34", dout_obj())), "D34 is input-only and does not support digital_output");
    expect_error(doc(pin("D35", pwm_obj())), "D35 is input-only and does not support pwm");
    expect_ok(doc(pin("D34", din_obj())), "input-only pin as digital input");
    expect_ok(doc(pin("VP", adc_obj())), "VP as adc");
    // Pulls.
    const std::string up = R"({"function":"digital_input","name":"n","debounce_scans":2,"pull":"up"})";
    const std::string down = R"({"function":"digital_input","name":"n","debounce_scans":2,"pull":"down"})";
    const std::string none = R"({"function":"digital_input","name":"n","debounce_scans":2,"pull":"none"})";
    expect_error(doc(pin("D34", up)), "D34 has no internal pull-up or pull-down");
    expect_error(doc(pin("VN", down)), "VN has no internal pull-up or pull-down");
    expect_ok(doc(pin("D34", none)), "pull none on an input-only pin");
    expect_ok(doc(pin("D18", up)), "pull up");
    expect_ok(doc(pin("D18", down)), "pull down");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":"n","debounce_scans":2,"pull":"pullup"})")), "pull must be");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":"n","debounce_scans":2,"pull":1})")), "pull must be a string");
}

static void test_required_fields_and_defaults(void)
{
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","average_length":2})")), "missing median_length");
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","median_length":3})")), "missing average_length");
    expect_error(doc(pin("D18", R"({"function":"digital_input","name":"a"})")), "missing debounce_scans");

    const ParseResult a = parse(doc(pin("D34", adc_obj())));
    TEST_ASSERT_TRUE(a.ok);
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D34":{"function":"adc","name":"n","median_length":3,"average_length":2,"threshold":0,"attenuation":"12db"}}})",
                             a.normalized.c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D18":{"function":"digital_input","name":"n","debounce_scans":2,"pull":"none"}}})",
                             parse(doc(pin("D18", din_obj()))).normalized.c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D19":{"function":"digital_output","name":"n","initial_value":0}}})",
                             parse(doc(pin("D19", dout_obj()))).normalized.c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D25":{"function":"pwm","name":"n","initial_value":0}}})",
                             parse(doc(pin("D25", pwm_obj()))).normalized.c_str());
    // Even N is normalized in the stored text (254 -> 255, 4 -> 5).
    TEST_ASSERT_TRUE(parse(adc_with("4", "1", "0")).normalized.find("\"median_length\":5,") != std::string::npos);

    // debounce_scans 1 ... 2,147,483,646.
    auto debounce = [](const std::string &v) { return doc(pin("D18", "{\"function\":\"digital_input\",\"name\":\"n\",\"debounce_scans\":" + v + "}")); };
    for (const char *ok : {"1", "2", "1.9", "2147483646"}) {
        expect_ok(debounce(ok), ok);
    }
    for (const char *bad : {"0", "0.9", "-1", "2147483647", "2147483648", "4294967297", "1e999", "1e10", "-1e10", "-2147483648", "\"2\"", "true"}) {
        expect_error(debounce(bad), "debounce_scans");
    }
}

static void test_shared_pwm_defaults_normalization_and_independent_initial_duties(void)
{
    const std::string two_pwm_pins =
        pin("D25", R"({"function":"pwm","name":"pwm0","initial_value":0})") + "," +
        pin("D26", R"({"function":"pwm","name":"pwm1","initial_value":512})");
    const ParseResult defaults = parse(doc(pin("D25", pwm_obj())));
    TEST_ASSERT_TRUE_MESSAGE(defaults.ok, defaults.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(1000u, defaults.config.pwm.frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(10, defaults.config.pwm.resolution_bits);
    TEST_ASSERT_EQUAL_STRING(
        R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D25":{"function":"pwm","name":"n","initial_value":0}}})",
        defaults.normalized.c_str());
    const ParseResult empty_settings = parse(doc(pin("D25", pwm_obj()), "10", "1", "{}"));
    TEST_ASSERT_TRUE_MESSAGE(empty_settings.ok, empty_settings.error.c_str());
    TEST_ASSERT_EQUAL_STRING(defaults.normalized.c_str(), empty_settings.normalized.c_str());

    const ParseResult frequency_only = parse(doc(two_pwm_pins, "10", "1", R"({"frequency_hz":2000})"));
    TEST_ASSERT_TRUE_MESSAGE(frequency_only.ok, frequency_only.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(2000u, frequency_only.config.pwm.frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(10, frequency_only.config.pwm.resolution_bits);

    const ParseResult resolution_only = parse(doc(two_pwm_pins, "10", "1", R"({"resolution_bits":12})"));
    TEST_ASSERT_TRUE_MESSAGE(resolution_only.ok, resolution_only.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(1000u, resolution_only.config.pwm.frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(12, resolution_only.config.pwm.resolution_bits);

    const ParseResult shared = parse(doc(two_pwm_pins, "10", "1", R"({"frequency_hz":1000,"resolution_bits":10})"));
    TEST_ASSERT_TRUE_MESSAGE(shared.ok, shared.error.c_str());
    const std::size_t d25 = static_cast<std::size_t>(board::lookup("D25").pin - board::kPins);
    const std::size_t d26 = static_cast<std::size_t>(board::lookup("D26").pin - board::kPins);
    TEST_ASSERT_EQUAL_UINT32(0u, shared.config.pins[d25].initial_value);
    TEST_ASSERT_EQUAL_UINT32(512u, shared.config.pins[d26].initial_value);
    TEST_ASSERT_EQUAL_STRING(
        R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D26":{"function":"pwm","name":"pwm1","initial_value":512},"D25":{"function":"pwm","name":"pwm0","initial_value":0}}})",
        shared.normalized.c_str());
    const std::size_t first_pwm = shared.normalized.find("\"pwm\":{\"frequency_hz\"");
    TEST_ASSERT_TRUE(first_pwm != std::string::npos);
    TEST_ASSERT_TRUE(shared.normalized.find("\"pwm\":{\"frequency_hz\"", first_pwm + 1) == std::string::npos);

    const std::string max_and_default =
        pin("D25", R"({"function":"pwm","name":"pwm0","initial_value":4095})") + "," +
        pin("D26", pwm_obj("pwm1"));
    const ParseResult different_duties = parse(doc(max_and_default, "10", "1", R"({"resolution_bits":12})"));
    TEST_ASSERT_TRUE_MESSAGE(different_duties.ok, different_duties.error.c_str());
    TEST_ASSERT_EQUAL_UINT32(4095u, different_duties.config.pins[d25].initial_value);
    TEST_ASSERT_EQUAL_UINT32(0u, different_duties.config.pins[d26].initial_value);
    expect_error(doc(pin("D25", R"({"function":"pwm","name":"pwm0","initial_value":4096})") + "," +
                     pin("D26", pwm_obj("pwm1")), "10", "1", R"({"resolution_bits":12})"),
                 "initial_value");
}

static void test_digital_output_initial_value(void)
{
    auto dout = [](const std::string &v) { return doc(pin("D19", "{\"function\":\"digital_output\",\"name\":\"n\",\"initial_value\":" + v + "}")); };
    for (const char *ok : {"0", "1", "1.9", "-0.5", "1e0"}) {
        expect_ok(dout(ok), ok);
    }
    for (const char *bad : {"2", "-1", "1e10", "1e999", "-1e10", "2147483647", "\"0\"", "true", "null"}) {
        expect_error(dout(bad), "initial_value");
    }
}

static void test_pwm_ranges_and_initial_value_limit(void)
{
    auto pwm = [](const std::string &f, const std::string &b, const std::string &v) {
        return doc(pin("D25", "{\"function\":\"pwm\",\"name\":\"n\",\"initial_value\":" + v + "}"), "10", "1",
                   "{\"frequency_hz\":" + f + ",\"resolution_bits\":" + b + "}");
    };
    // The static ranges are 1..40,000,000 Hz and 1..20 bits; the pairs below are achievable.
    expect_ok(pwm("39063", "1", "0"), "lowest frequency that is achievable at 1 bit");
    expect_ok(pwm("40000000", "1", "1"), "maximum frequency at 1 bit");
    expect_ok(pwm("1", "20", "1048575"), "minimum frequency at the maximum resolution");
    expect_ok(pwm("1000", "10", "1023"), "10 bits: 1023");
    expect_error(pwm("1000", "10", "1024"), "initial_value");
    expect_error(pwm("40000000", "1", "2"), "initial_value");
    expect_error(pwm("1", "20", "1048576"), "initial_value");
    expect_error(pwm("1000", "10", "-1"), "initial_value");
    expect_error(pwm("0", "10", "0"), "frequency_hz");
    expect_error(pwm("40000001", "10", "0"), "frequency_hz");
    expect_error(pwm("-1", "10", "0"), "frequency_hz");
    expect_error(pwm("1e999", "10", "0"), "frequency_hz");
    expect_error(pwm("1e10", "10", "0"), "frequency_hz");
    expect_error(pwm("2147483647", "10", "0"), "frequency_hz");
    expect_error(pwm("1000", "0", "0"), "resolution_bits");
    expect_error(pwm("1000", "21", "0"), "resolution_bits");
    expect_error(pwm("1000", "1e999", "0"), "resolution_bits");
    expect_error(pwm("1000", "-1e10", "0"), "resolution_bits");
    expect_error(pwm("\"1000\"", "10", "0"), "frequency_hz must be a number");
    expect_error(pwm("1000", "null", "0"), "resolution_bits must be a number");
    expect_error(doc("", "10", "1", R"({"frequency_hz":1000,"resolution_bits":1})"), "cannot be achieved");

    // Legacy per-pin clock fields are unknown under schema v1.
    expect_error(doc(pin("D25", R"({"function":"pwm","name":"n","frequency_hz":1000})")), "unknown field 'frequency_hz'");
    expect_error(doc(pin("D25", R"({"function":"pwm","name":"n","resolution_bits":10})")), "unknown field 'resolution_bits'");
}

static void test_whole_configuration_is_rejected_on_any_error(void)
{
    // A valid pin followed by an invalid one: nothing is returned.
    const ParseResult r = parse(doc(pin("D18", din_obj("a")) + "," + pin("D2", dout_obj("b"))));
    TEST_ASSERT_FALSE(r.ok);
    TEST_ASSERT_TRUE(r.normalized.empty());
    TEST_ASSERT_TRUE(r.error.find("D2 is a reserved boot-strapping pin") != std::string::npos);
    for (const app_config::PinConfig &p : r.config.pins) {
        TEST_ASSERT_FALSE(p.used);
    }
    // An error does not affect an earlier successful result.
    const ParseResult good = parse(doc(pin("D18", din_obj("a"))));
    const std::string before = good.normalized;
    (void)parse("not json");
    TEST_ASSERT_EQUAL_STRING(before.c_str(), good.normalized.c_str());
    (void)first_pin_check(good);
}

static void test_size_limit_is_checked_before_parsing_and_allocating(void)
{
    const std::string base = doc("");
    // Exactly 8,192 bytes of valid JSON is accepted; one more byte is rejected.
    const std::string exact = base + std::string(app_config::kMaxJsonBytes - base.size(), ' ');
    TEST_ASSERT_EQUAL_UINT32(8192u, exact.size());
    expect_ok(exact, "exactly 8192 bytes");
    expect_error(exact + " ", "larger than 8192 bytes");

    // Oversize garbage reports the size error, not a syntax error, i.e. the parser never ran.
    expect_error(std::string(8193, 'x'), "larger than 8192 bytes");

    // A 1 MiB input is rejected without any allocation of that order.
    const std::string huge(1024 * 1024, '{');
    g_max_alloc = 0;
    const ParseResult r = parse(huge);
    TEST_ASSERT_FALSE(r.ok);
    TEST_ASSERT_TRUE_MESSAGE(g_max_alloc < 1024, "no allocation proportional to the oversize input");
}

static void test_full_valid_pin_map_fits_in_the_8192_byte_normalized_form(void)
{
    // The 19 eligible pins with 32-character names, within the peripheral limits of M2.1: 6 ADC pins (maximum filter values),
    // 8 PWM pins (the maximum number of channels) sharing one timer, and 5 digital inputs.
    const char *adc_pins[] = {"VP", "VN", "D32", "D33", "D34", "D35"};
    const char *pwm_pins[] = {"D4", "RX2", "TX2", "D18", "D19", "D21", "D22", "D23"};
    const char *din_pins[] = {"D13", "D14", "D27", "D26", "D25"};
    std::string pins;
    int index = 10;
    auto name = [&]() { return std::string(30, 'n') + std::to_string(index++); };
    for (const char *label : adc_pins) {
        pins += (pins.empty() ? "" : ",") + pin(label, "{\"function\":\"adc\",\"name\":\"" + name() +
                                                "\",\"median_length\":255,\"average_length\":65535,\"threshold\":2147483646}");
    }
    for (const char *label : pwm_pins) {
        pins += "," + pin(label, "{\"function\":\"pwm\",\"name\":\"" + name() + "\",\"initial_value\":1048575}");
    }
    for (const char *label : din_pins) {
        pins += "," + pin(label, "{\"function\":\"digital_input\",\"name\":\"" + name() + "\",\"debounce_scans\":2147483646,\"pull\":\"down\"}");
    }
    const std::string input = doc(pins, "2147483640", "1", R"({"frequency_hz":1,"resolution_bits":20})");
    const ParseResult r = parse(input);
    TEST_ASSERT_TRUE_MESSAGE(r.ok, r.error.c_str());
    int used = 0;
    for (const app_config::PinConfig &p : r.config.pins) {
        used += p.used;
    }
    TEST_ASSERT_EQUAL_INT(19, used);
    TEST_ASSERT_TRUE(r.normalized.size() <= app_config::kMaxJsonBytes);
    TEST_ASSERT_EQUAL_STRING(r.normalized.c_str(), parse(r.normalized).normalized.c_str());  // idempotent
    TEST_ASSERT_EQUAL_UINT32(1u, r.config.pwm.frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(20, r.config.pwm.resolution_bits);
    std::printf("full 19-pin map: input %zu bytes, normalized %zu bytes (limit %zu)\n", input.size(), r.normalized.size(),
                app_config::kMaxJsonBytes);
    // All 19 pins really are the eligible ones: any 20th pin is one of the six reserved/console pins and is rejected.
    const std::string settings = R"({"frequency_hz":1,"resolution_bits":20})";
    expect_error(doc(pins + "," + pin("D2", dout_obj("zz")), "2147483640", "1", settings), "D2 is a reserved boot-strapping pin");
    expect_error(doc(pins + "," + pin("RX0", dout_obj("zz")), "2147483640", "1", settings), "RX0 is reserved for the UART0 console");
}

static void test_adc_attenuation(void)
{
    const char *names[] = {"0db", "2.5db", "6db", "12db"};
    const app_config::AdcAttenuation values[] = {app_config::AdcAttenuation::Db0, app_config::AdcAttenuation::Db2_5,
                                                  app_config::AdcAttenuation::Db6, app_config::AdcAttenuation::Db12};
    for (std::size_t i = 0; i < 4; ++i) {
        const auto r = parse(doc(pin("D34", "{\"function\":\"adc\",\"name\":\"a\",\"median_length\":1,\"average_length\":1,\"attenuation\":\"" + std::string(names[i]) + "\"}")));
        TEST_ASSERT_TRUE_MESSAGE(r.ok, r.error.c_str());
        TEST_ASSERT_EQUAL_INT(static_cast<int>(values[i]), static_cast<int>(r.config.pins[board::lookup("D34").pin - board::kPins].attenuation));
        TEST_ASSERT_EQUAL_STRING(r.normalized.c_str(), parse(r.normalized).normalized.c_str());
    }
    for (const char *bad : {"\"\"", "\"11db\"", "\"12DB\"", "null", "12", "true", "{}", "[]"}) {
        expect_error(doc(pin("D34", "{\"function\":\"adc\",\"name\":\"a\",\"median_length\":1,\"average_length\":1,\"attenuation\":" + std::string(bad) + "}")), "attenuation");
    }
    expect_error(doc(pin("D34", R"({"function":"adc","name":"a","median_length":1,"average_length":1,"attenuation":"12db\u0000extra"})")), "NUL");
    for (const char *function : {"digital_input", "digital_output", "pwm"}) {
        expect_error(doc(pin("D18", "{\"function\":\"" + std::string(function) + "\",\"name\":\"a\",\"attenuation\":\"12db\"}")), "unknown field 'attenuation'");
    }
    const auto two = parse(doc(pin("D32", R"({"function":"adc","name":"a","median_length":1,"average_length":1,"attenuation":"0db"})") + "," +
                               pin("D33", R"({"function":"adc","name":"b","median_length":1,"average_length":1,"attenuation":"6db"})")));
    TEST_ASSERT_TRUE_MESSAGE(two.ok, two.error.c_str());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(app_config::AdcAttenuation::Db0), static_cast<int>(two.config.pins[board::lookup("D32").pin - board::kPins].attenuation));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(app_config::AdcAttenuation::Db6), static_cast<int>(two.config.pins[board::lookup("D33").pin - board::kPins].attenuation));
}

static void test_normalization_is_idempotent_for_varied_inputs(void)
{
    const std::vector<std::string> inputs = {
        doc(pin("D34", R"({"function":"adc","name":"a","median_length":254,"average_length":65535.5,"threshold":-0.5})"), "7"),
        doc(pin("D18", R"({"function":"digital_input","name":"a","debounce_scans":2147483646,"pull":"up"})"), "15"),
        doc(pin("D19", R"({"function":"digital_output","name":"a","initial_value":1})") + "," + pin("D25", pwm_obj("p")), "10.5"),
    };
    for (const std::string &input : inputs) {
        const ParseResult r = parse(input);
        TEST_ASSERT_TRUE_MESSAGE(r.ok, r.error.c_str());
        const ParseResult again = parse(r.normalized);
        TEST_ASSERT_TRUE(again.ok);
        TEST_ASSERT_EQUAL_STRING(r.normalized.c_str(), again.normalized.c_str());
        TEST_ASSERT_EQUAL_STRING(r.normalized.c_str(), parse(input).normalized.c_str());
    }
    TEST_ASSERT_EQUAL_UINT32(10u, parse(inputs[2]).config.scan_interval_ms);
    TEST_ASSERT_EQUAL_UINT32(20u, parse(inputs[1]).config.scan_interval_ms);
    TEST_ASSERT_EQUAL_UINT32(10u, parse(inputs[0]).config.scan_interval_ms);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_plan_example_is_accepted_and_normalized_deterministically);
    RUN_TEST(test_empty_pin_map_and_built_in_empty_configuration);
    RUN_TEST(test_top_level_required_fields_and_types);
    RUN_TEST(test_scan_interval_rounds_up_to_10_ms_and_validates_range);
    RUN_TEST(test_filter_numbers_follow_the_valueint_rules);
    RUN_TEST(test_structure_complete_document_duplicates_and_unknown_fields);
    RUN_TEST(test_function_field);
    RUN_TEST(test_names);
    RUN_TEST(test_board_rules_give_pin_specific_errors);
    RUN_TEST(test_required_fields_and_defaults);
    RUN_TEST(test_shared_pwm_defaults_normalization_and_independent_initial_duties);
    RUN_TEST(test_digital_output_initial_value);
    RUN_TEST(test_pwm_ranges_and_initial_value_limit);
    RUN_TEST(test_whole_configuration_is_rejected_on_any_error);
    RUN_TEST(test_size_limit_is_checked_before_parsing_and_allocating);
    RUN_TEST(test_full_valid_pin_map_fits_in_the_8192_byte_normalized_form);
    RUN_TEST(test_normalization_is_idempotent_for_varied_inputs);
    RUN_TEST(test_adc_attenuation);
    return UNITY_END();
}

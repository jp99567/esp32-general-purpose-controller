#include "app_config.hpp"

#include <cstring>
#include <initializer_list>
#include <memory>

#include "block_filter.hpp"
#include "cJSON.h"
#include "debounce.hpp"

namespace app_config {

namespace {

const char *function_name(board::Function f)
{
    switch (f) {
    case board::Function::DigitalInput: return "digital_input";
    case board::Function::DigitalOutput: return "digital_output";
    case board::Function::Pwm: return "pwm";
    case board::Function::Adc: return "adc";
    }
    return "";
}

const char *pull_name(board::Pull p)
{
    switch (p) {
    case board::Pull::None: return "none";
    case board::Pull::Up: return "up";
    case board::Pull::Down: return "down";
    }
    return "";
}

const char *attenuation_name(AdcAttenuation a)
{
    switch (a) {
    case AdcAttenuation::Db0: return "0db";
    case AdcAttenuation::Db2_5: return "2.5db";
    case AdcAttenuation::Db6: return "6db";
    case AdcAttenuation::Db12: return "12db";
    }
    return "";
}

// Text from the input is only echoed in an error message when it is a syntactically valid name.
std::string quoted(std::string_view text)
{
    return is_valid_name_syntax(text) ? "'" + std::string(text) + "'" : std::string("<invalid>");
}

std::string_view key_of(const cJSON *item) { return item->string != nullptr ? std::string_view(item->string) : std::string_view(); }

// cJSON stores strings as NUL-terminated text, so an escaped NUL would hide a suffix from validation.
bool has_escaped_nul(std::string_view json)
{
    bool in_string = false;
    for (std::size_t i = 0; i < json.size(); ++i) {
        if (json[i] == '"' && !in_string) {
            in_string = true;
        } else if (json[i] == '"' && in_string) {
            in_string = false;
        } else if (in_string && json[i] == '\\' && i + 1 < json.size()) {
            if (json.substr(i + 1, 5) == "u0000") return true;
            ++i;
        }
    }
    return false;
}

bool check_duplicates(const cJSON *object, const std::string &where, std::string &error)
{
    for (const cJSON *a = object->child; a != nullptr; a = a->next) {
        for (const cJSON *b = a->next; b != nullptr; b = b->next) {
            if (key_of(a) == key_of(b)) {
                error = where + ": duplicate key " + quoted(key_of(a));
                return false;
            }
        }
    }
    return true;
}

bool check_unknown(const cJSON *object, std::initializer_list<std::string_view> allowed, const std::string &where, std::string &error)
{
    for (const cJSON *a = object->child; a != nullptr; a = a->next) {
        bool known = false;
        for (const std::string_view k : allowed) {
            known = known || k == key_of(a);
        }
        if (!known) {
            error = where + ": unknown field " + quoted(key_of(a));
            return false;
        }
    }
    return true;
}

// Reads an integer field: cJSON_IsNumber() first, then valueint (C-040). `value` stays unset for an absent optional field.
bool read_int(const cJSON *object, const char *key, bool required, const std::string &where, std::optional<int64_t> &value,
              std::string &error)
{
    value.reset();
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (item == nullptr) {
        if (required) {
            error = where + ": missing " + key;
            return false;
        }
        return true;
    }
    if (!cJSON_IsNumber(item)) {
        error = where + ": " + key + " must be a number";
        return false;
    }
    value = item->valueint;
    return true;
}

bool read_string(const cJSON *object, const char *key, bool required, const std::string &where, std::string_view &value,
                 std::string &error)
{
    value = {};
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (item == nullptr) {
        if (required) {
            error = where + ": missing " + key;
            return false;
        }
        return true;
    }
    if (!cJSON_IsString(item) || item->valuestring == nullptr) {
        error = where + ": " + key + " must be a string";
        return false;
    }
    value = item->valuestring;
    return true;
}

std::string range_error(const std::string &where, const char *key, const char *range)
{
    return where + ": " + key + " out of range (" + range + ")";
}

std::string board_error(board::Status status, const std::string &label, board::Function function)
{
    switch (status) {
    case board::Status::BootStrapReserved: return label + " is a reserved boot-strapping pin";
    case board::Status::ConsoleReserved: return label + " is reserved for the UART0 console";
    case board::Status::InputOnly: return label + " is input-only and does not support " + function_name(function);
    case board::Status::NoAdc1: return label + " has no ADC1 channel";
    case board::Status::Adc2Unsupported: return label + " is an ADC2 pin; ADC2 is not supported";
    case board::Status::NoInternalPull: return label + " has no internal pull-up or pull-down";
    case board::Status::NotConfigurable: return label + " is not a configurable pin";
    case board::Status::UnknownLabel: return "unknown pin label " + quoted(label);
    case board::Status::Ok: break;
    }
    return label + ": pin not usable";
}

bool parse_pin(const cJSON *entry, Configuration &config, std::string &error)
{
    const std::string_view label = key_of(entry);
    const board::Lookup found = board::lookup(label);
    if (found.status != board::Status::Ok) {
        error = board_error(found.status, std::string(label), board::Function::DigitalInput);
        return false;
    }
    const std::string where(label);
    if (!cJSON_IsObject(entry)) {
        error = where + ": pin settings must be an object";
        return false;
    }
    if (!check_duplicates(entry, where, error)) {
        return false;
    }

    std::string_view function_text;
    if (!read_string(entry, "function", true, where, function_text, error)) {
        return false;
    }
    board::Function function = board::Function::DigitalInput;
    if (function_text == "adc") {
        function = board::Function::Adc;
    } else if (function_text == "digital_input") {
        function = board::Function::DigitalInput;
    } else if (function_text == "digital_output") {
        function = board::Function::DigitalOutput;
    } else if (function_text == "pwm") {
        function = board::Function::Pwm;
    } else {
        error = where + ": unknown function " + quoted(function_text);
        return false;
    }

    bool keys_ok = false;
    switch (function) {
    case board::Function::Adc:
        keys_ok = check_unknown(entry, {"function", "name", "median_length", "average_length", "threshold", "attenuation"}, where, error);
        break;
    case board::Function::DigitalInput:
        keys_ok = check_unknown(entry, {"function", "name", "debounce_scans", "pull"}, where, error);
        break;
    case board::Function::DigitalOutput:
        keys_ok = check_unknown(entry, {"function", "name", "initial_value"}, where, error);
        break;
    case board::Function::Pwm:
        keys_ok = check_unknown(entry, {"function", "name", "initial_value"}, where, error);
        break;
    }
    if (!keys_ok) {
        return false;
    }

    const board::Status status = board::check_function(*found.pin, function);
    if (status != board::Status::Ok) {
        error = board_error(status, where, function);
        return false;
    }

    PinConfig pin;
    pin.used = true;
    pin.function = function;

    std::string_view name;
    if (!read_string(entry, "name", true, where, name, error)) {
        return false;
    }
    if (!is_valid_name_syntax(name)) {
        error = where + ": name must be 1 to 32 characters of A-Z a-z 0-9 _ -";
        return false;
    }
    if (is_reserved_name(name)) {
        error = where + ": reserved name " + quoted(name);
        return false;
    }
    for (const PinConfig &other : config.pins) {
        if (other.used && name == other.name) {
            error = where + ": duplicate name " + quoted(name);
            return false;
        }
    }
    std::memcpy(pin.name, name.data(), name.size());

    std::optional<int64_t> v;
    switch (function) {
    case board::Function::Adc: {
        if (!read_int(entry, "median_length", true, where, v, error)) return false;
        const auto n = block_filter::normalize_median_length(*v);
        if (!n) { error = range_error(where, "median_length", "1..255"); return false; }
        pin.median_length = *n;
        if (!read_int(entry, "average_length", true, where, v, error)) return false;
        const auto m = block_filter::validate_average_length(*v);
        if (!m) { error = range_error(where, "average_length", "1..65535"); return false; }
        pin.average_length = *m;
        if (!read_int(entry, "threshold", false, where, v, error)) return false;
        const auto h = block_filter::validate_threshold(v ? *v : block_filter::kDefaultThreshold);
        if (!h) { error = range_error(where, "threshold", "0..2147483646"); return false; }
        pin.threshold = *h;
        std::string_view attenuation;
        if (!read_string(entry, "attenuation", false, where, attenuation, error)) return false;
        if (cJSON_GetObjectItemCaseSensitive(entry, "attenuation") != nullptr) {
            if (attenuation == "0db") pin.attenuation = AdcAttenuation::Db0;
            else if (attenuation == "2.5db") pin.attenuation = AdcAttenuation::Db2_5;
            else if (attenuation == "6db") pin.attenuation = AdcAttenuation::Db6;
            else if (attenuation == "12db") pin.attenuation = AdcAttenuation::Db12;
            else { error = where + ": attenuation must be \"0db\", \"2.5db\", \"6db\" or \"12db\""; return false; }
        }
        break;
    }
    case board::Function::DigitalInput: {
        if (!read_int(entry, "debounce_scans", true, where, v, error)) return false;
        const auto k = debounce::validate_debounce_scans(*v);
        if (!k) { error = range_error(where, "debounce_scans", "1..2147483646"); return false; }
        pin.debounce_scans = *k;
        std::string_view pull_text;
        if (!read_string(entry, "pull", false, where, pull_text, error)) return false;
        if (pull_text.empty() || pull_text == "none") {
            pin.pull = board::Pull::None;
        } else if (pull_text == "up") {
            pin.pull = board::Pull::Up;
        } else if (pull_text == "down") {
            pin.pull = board::Pull::Down;
        } else {
            error = where + ": pull must be \"none\", \"up\" or \"down\"";
            return false;
        }
        const board::Status pull_status = board::check_pull(*found.pin, pin.pull);
        if (pull_status != board::Status::Ok) {
            error = board_error(pull_status, where, function);
            return false;
        }
        break;
    }
    case board::Function::DigitalOutput: {
        if (!read_int(entry, "initial_value", false, where, v, error)) return false;
        const int64_t initial = v ? *v : 0;
        if (initial < 0 || initial > 1) { error = range_error(where, "initial_value", "0..1"); return false; }
        pin.initial_value = static_cast<uint32_t>(initial);
        break;
    }
    case board::Function::Pwm: {
        if (!read_int(entry, "initial_value", false, where, v, error)) return false;
        const int64_t initial = v ? *v : 0;
        if (initial < 0 || initial > (int64_t{1} << config.pwm.resolution_bits) - 1) {
            error = range_error(where, "initial_value", "0..2^pwm.resolution_bits-1");
            return false;
        }
        pin.initial_value = static_cast<uint32_t>(initial);
        break;
    }
    }

    config.pins[found.pin - board::kPins] = pin;
    return true;
}

bool parse_pwm_settings(const cJSON *object, Configuration &config, std::string &error)
{
    if (object != nullptr) {
        if (!cJSON_IsObject(object)) {
            error = "pwm must be an object";
            return false;
        }
        if (!check_duplicates(object, "pwm", error) ||
            !check_unknown(object, {"frequency_hz", "resolution_bits"}, "pwm", error)) {
            return false;
        }

        std::optional<int64_t> value;
        if (!read_int(object, "frequency_hz", false, "pwm", value, error)) {
            return false;
        }
        const int64_t frequency = value ? *value : kDefaultPwmFrequencyHz;
        if (frequency < 1 || frequency > kMaxPwmFrequencyHz) {
            error = range_error("pwm", "frequency_hz", "1..40000000");
            return false;
        }
        config.pwm.frequency_hz = static_cast<uint32_t>(frequency);

        if (!read_int(object, "resolution_bits", false, "pwm", value, error)) {
            return false;
        }
        const int64_t bits = value ? *value : kDefaultPwmResolutionBits;
        if (bits < 1 || bits > kMaxPwmResolutionBits) {
            error = range_error("pwm", "resolution_bits", "1..20");
            return false;
        }
        config.pwm.resolution_bits = static_cast<uint8_t>(bits);
    }

    switch (check_pwm_pair(config.pwm.frequency_hz, config.pwm.resolution_bits)) {
    case PwmPairStatus::Ok:
        return true;
    case PwmPairStatus::TooFast:
        error = "pwm: frequency_hz " + std::to_string(config.pwm.frequency_hz) + " with resolution_bits " +
                std::to_string(config.pwm.resolution_bits) +
                " cannot be achieved by the LEDC timer: reduce frequency_hz or resolution_bits";
        return false;
    case PwmPairStatus::TooSlow:
        error = "pwm: frequency_hz " + std::to_string(config.pwm.frequency_hz) + " with resolution_bits " +
                std::to_string(config.pwm.resolution_bits) +
                " cannot be achieved by the LEDC timer: increase frequency_hz or resolution_bits";
        return false;
    }
    return false;
}

bool check_pwm_channel_limit(const Configuration &config, std::string &error)
{
    std::size_t channel_count = 0;
    for (std::size_t i = 0; i < kPinCount; ++i) {
        const PinConfig &pin = config.pins[i];
        if (!pin.used || pin.function != board::Function::Pwm) {
            continue;
        }
        if (channel_count == kMaxPwmChannels) {
            error = std::string(board::kPins[i].label) + ": PWM channel limit exceeded: at most " +
                    std::to_string(kMaxPwmChannels) + " PWM pins are supported";
            return false;
        }
        ++channel_count;
    }
    return true;
}

void append_u(std::string &out, uint64_t value) { out += std::to_string(value); }

}  // namespace

bool is_valid_name_syntax(std::string_view name)
{
    if (name.empty() || name.size() > kMaxNameLength) {
        return false;
    }
    for (const char c : name) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool is_reserved_name(std::string_view name)
{
    return name == "availability" || name == "config" || name == "request" || name == "response";
}

Configuration empty_configuration() { return Configuration{}; }

std::optional<std::string> serialize(const Configuration &config)
{
    std::string out = "{\"version\":1,\"scan_interval_ms\":";
    append_u(out, config.scan_interval_ms);
    out += ",\"pwm\":{\"frequency_hz\":";
    append_u(out, config.pwm.frequency_hz);
    out += ",\"resolution_bits\":";
    append_u(out, config.pwm.resolution_bits);
    out += "},\"pins\":{";
    bool first = true;
    for (std::size_t i = 0; i < kPinCount; ++i) {
        const PinConfig &p = config.pins[i];
        if (!p.used) {
            continue;
        }
        if (!first) {
            out += ',';
        }
        first = false;
        out += '"';
        out += board::kPins[i].label;
        out += "\":{\"function\":\"";
        out += function_name(p.function);
        out += "\",\"name\":\"";
        out += p.name;
        out += '"';
        switch (p.function) {
        case board::Function::Adc:
            out += ",\"median_length\":";
            append_u(out, p.median_length);
            out += ",\"average_length\":";
            append_u(out, p.average_length);
            out += ",\"threshold\":";
            append_u(out, p.threshold);
            out += ",\"attenuation\":\"";
            out += attenuation_name(p.attenuation);
            out += '"';
            break;
        case board::Function::DigitalInput:
            out += ",\"debounce_scans\":";
            append_u(out, p.debounce_scans);
            out += ",\"pull\":\"";
            out += pull_name(p.pull);
            out += '"';
            break;
        case board::Function::DigitalOutput:
            out += ",\"initial_value\":";
            append_u(out, p.initial_value);
            break;
        case board::Function::Pwm:
            out += ",\"initial_value\":";
            append_u(out, p.initial_value);
            break;
        }
        out += '}';
    }
    out += "}}";
    if (out.size() > kMaxJsonBytes) {
        return std::nullopt;
    }
    return out;
}

ParseResult parse(std::string_view json)
{
    ParseResult result;
    if (json.size() > kMaxJsonBytes) {  // before any copy or parse
        result.error = "configuration larger than 8192 bytes";
        return result;
    }
    if (json.find('\0') != std::string_view::npos || has_escaped_nul(json)) {
        result.error = "configuration contains a NUL byte";
        return result;
    }

    // cJSON needs a NUL inside the given length to accept "no trailing content" (cJSON_ParseWithLengthOpts, require_null_terminated).
    const std::string text(json);
    const std::unique_ptr<cJSON, void (*)(cJSON *)> root(cJSON_ParseWithLengthOpts(text.c_str(), text.size() + 1, nullptr, true), cJSON_Delete);
    if (!root) {
        result.error = "invalid JSON (syntax error, truncated input or trailing content)";
        return result;
    }
    std::string &error = result.error;
    if (!cJSON_IsObject(root.get())) {
        error = "configuration must be a JSON object";
        return result;
    }
    const std::string top = "configuration";
    if (!check_duplicates(root.get(), top, error) ||
        !check_unknown(root.get(), {"version", "scan_interval_ms", "pwm", "pins"}, top, error)) {
        return result;
    }

    std::optional<int64_t> v;
    if (!read_int(root.get(), "version", true, top, v, error)) {
        return result;
    }
    if (*v != 1) {
        error = top + ": unsupported version (only 1 is supported)";
        return result;
    }
    if (!read_int(root.get(), "scan_interval_ms", true, top, v, error)) {
        return result;
    }
    const auto interval = round_scan_interval_ms(*v);
    if (!interval) {
        error = range_error(top, "scan_interval_ms", "1..2147483640");
        return result;
    }
    result.config.scan_interval_ms = *interval;

    if (!parse_pwm_settings(cJSON_GetObjectItemCaseSensitive(root.get(), "pwm"), result.config, error)) {
        result.config = Configuration{};
        return result;
    }

    const cJSON *pins = cJSON_GetObjectItemCaseSensitive(root.get(), "pins");
    if (pins == nullptr) {
        error = top + ": missing pins";
        return result;
    }
    if (!cJSON_IsObject(pins)) {
        error = top + ": pins must be an object";
        return result;
    }
    if (!check_duplicates(pins, "pins", error)) {
        return result;
    }
    for (const cJSON *entry = pins->child; entry != nullptr; entry = entry->next) {
        if (!parse_pin(entry, result.config, error)) {
            result.config = Configuration{};
            return result;
        }
    }

    if (!check_pwm_channel_limit(result.config, error)) {
        result.config = Configuration{};
        return result;
    }

    std::optional<std::string> normalized = serialize(result.config);
    if (!normalized) {
        error = "normalized configuration larger than 8192 bytes";
        result.config = Configuration{};
        return result;
    }
    result.normalized = std::move(*normalized);
    result.ok = true;
    return result;
}

}  // namespace app_config

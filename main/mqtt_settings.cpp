#include "mqtt_settings.hpp"

#include "app_config.hpp"

#include <utility>

namespace mqtt_settings {
namespace {
constexpr size_t kMaxStoredBytes = 1024;
bool clean(std::string_view value, size_t max, bool empty_ok)
{
    if ((!empty_ok && value.empty()) || value.size() > max) return false;
    for (unsigned char c : value) {
        if (c < 0x20 || c > 0x7e) return false;
    }
    return true;
}

bool path_valid(std::string_view path)
{
    if (path.empty() || path.size() > 128) return false;
    while (true) {
        const auto separator = path.find('/');
        if (!app_config::is_valid_name_syntax(path.substr(0, separator))) return false;
        if (separator == path.npos) return true;
        path.remove_prefix(separator + 1);
    }
}

bool uri_valid(std::string_view uri)
{
    const auto scheme_end = uri.find("://");
    if (scheme_end == uri.npos) return false;
    const auto scheme = uri.substr(0, scheme_end);
    if (scheme != "mqtt" && scheme != "mqtts" && scheme != "ws" && scheme != "wss") return false;
    uri.remove_prefix(scheme_end + 3);
    auto authority = uri.substr(0, uri.find_first_of("/?#"));
    const auto at = authority.rfind('@');
    if (at != authority.npos) authority.remove_prefix(at + 1);
    if (authority.empty()) return false;
    std::string_view port;
    if (authority.front() == '[') {
        const auto close = authority.find(']');
        if (close == authority.npos || close == 1) return false;
        const auto tail = authority.substr(close + 1);
        if (!tail.empty()) {
            if (tail.front() != ':') return false;
            port = tail.substr(1);
            if (port.empty()) return false;
        }
    } else {
        const auto colon = authority.find(':');
        if (colon == 0) return false;
        if (colon != authority.npos) {
            port = authority.substr(colon + 1);
            if (port.empty()) return false;
        }
    }
    unsigned value = 0;
    for (char c : port) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + static_cast<unsigned>(c - '0');
        if (value > 65535) return false;
    }
    return port.empty() || value > 0;
}
}

bool valid(const Settings &s)
{
    return clean(s.uri, 256, false) && s.uri.find(' ') == s.uri.npos && uri_valid(s.uri) &&
           clean(s.username, 128, true) &&
           clean(s.password, 128, true) && path_valid(s.base_path) &&
           app_config::is_valid_name_syntax(s.station);
}

bool encode(const Settings &s, std::string &out)
{
    if (!valid(s)) return false;
    out.assign("M1", 2);
    for (const auto *part : {&s.uri, &s.username, &s.password, &s.base_path, &s.station}) {
        const size_t size = part->size();
        out.push_back(static_cast<char>(size >> 8));
        out.push_back(static_cast<char>(size & 0xff));
        out.append(*part);
    }
    return true;
}

bool decode(std::string_view input, Settings &out)
{
    if (input.size() > kMaxStoredBytes || input.size() < 2 || input.substr(0, 2) != "M1") return false;
    input.remove_prefix(2);
    Settings result;
    size_t index = 0;
    for (auto *part : {&result.uri, &result.username, &result.password, &result.base_path, &result.station}) {
        if (input.size() < 2) return false;
        const size_t size = (static_cast<unsigned char>(input[0]) << 8) | static_cast<unsigned char>(input[1]);
        input.remove_prefix(2);
        const size_t max = index == 0 ? 256 : index == 4 ? 32 : 128;
        if (size > max || size > input.size()) return false;
        part->assign(input.data(), size);
        input.remove_prefix(size);
        ++index;
    }
    if (!input.empty() || !valid(result)) return false;
    out = std::move(result);
    return true;
}

config_store::Storage::ReadResult load(config_store::Storage &storage, Settings &settings)
{
    std::string bytes;
    auto result = storage.read(bytes, kMaxStoredBytes);
    if (result.status == config_store::Storage::ReadStatus::Ok && !decode(bytes, settings))
        return {config_store::Storage::ReadStatus::Error, 0};
    return result;
}

bool save(config_store::Storage &storage, const Settings &settings)
{
    std::string bytes;
    if (!encode(settings, bytes)) return false;
    return storage.write(bytes) == 0 && storage.commit() == 0;
}
}

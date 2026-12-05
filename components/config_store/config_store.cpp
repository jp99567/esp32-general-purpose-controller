#include "config_store.hpp"

namespace config_store {

StoredResult ConfigStore::read_stored()
{
    StoredResult result;
    std::string blob;
    const Storage::ReadResult read = storage_.read(blob, app_config::kMaxJsonBytes);
    if (read.status == Storage::ReadStatus::NotFound) result.reason = "no stored configuration";
    else if (read.status == Storage::ReadStatus::TooLarge) result.reason = "stored configuration is larger than 8192 bytes";
    else if (read.status == Storage::ReadStatus::Error)
        result.reason = "stored configuration could not be read (error " + std::to_string(read.code) + ")";
    else {
        const auto parsed = app_config::parse(blob);
        if (parsed.ok) {
            result.ok = true;
            result.json = parsed.normalized;
        } else result.reason = "stored configuration is invalid: " + parsed.error;
    }
    return result;
}

LoadResult ConfigStore::load()
{
    LoadResult result;
    result.config = app_config::empty_configuration();

    std::string blob;
    const Storage::ReadResult read = storage_.read(blob, app_config::kMaxJsonBytes);
    switch (read.status) {
    case Storage::ReadStatus::NotFound:
        result.reason = "no stored configuration";
        break;
    case Storage::ReadStatus::TooLarge:
        result.reason = "stored configuration is larger than 8192 bytes";
        break;
    case Storage::ReadStatus::Error:
        result.reason = "stored configuration could not be read (error " + std::to_string(read.code) + ")";
        break;
    case Storage::ReadStatus::Ok: {
        const app_config::ParseResult parsed = app_config::parse(blob);
        if (parsed.ok) {
            result.config = parsed.config;
            result.from_store = true;
        } else {
            result.reason = "stored configuration is invalid: " + parsed.error;
        }
        break;
    }
    }
    active_ = result.config;
    return result;
}

SaveResult ConfigStore::save(std::string_view json)
{
    SaveResult result;
    const app_config::ParseResult parsed = app_config::parse(json);
    if (!parsed.ok) {
        result.status = SaveStatus::Invalid;
        result.message = parsed.error;
        return result;
    }
    result.normalized = parsed.normalized;

    std::string stored;
    const Storage::ReadResult read = storage_.read(stored, app_config::kMaxJsonBytes);
    if (read.status == Storage::ReadStatus::Ok && stored == parsed.normalized) {
        result.status = SaveStatus::Unchanged;
        result.message = "configuration unchanged, nothing written";
        return result;
    }

    if (const int code = storage_.write(parsed.normalized); code != 0) {
        result.status = SaveStatus::WriteFailed;
        result.code = code;
        result.message = "writing the configuration failed (error " + std::to_string(code) + "); the stored state is not guaranteed";
        return result;
    }
    if (const int code = storage_.commit(); code != 0) {
        result.status = SaveStatus::CommitFailed;
        result.code = code;
        result.message = "committing the configuration failed (error " + std::to_string(code) + "); the stored state is not guaranteed";
        return result;
    }
    result.status = SaveStatus::Saved;
    result.message = "configuration saved; it becomes active after a reboot";
    return result;
}

}  // namespace config_store

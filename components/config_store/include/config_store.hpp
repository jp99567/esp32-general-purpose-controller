#pragma once

// Persistence of the normalized application configuration as ONE blob (PLAN §5; DECISIONS.md C-010, C-026, C-028, C-041, C-043).
// The NVS calls sit behind the narrow `Storage` interface so that host tests can fake them; the real implementation is
// NvsStorage (nvs_storage.hpp, target only). Neither class erases anything. Live I/O activation is M2.7; power-loss behavior is M6.2.

#include <cstddef>
#include <string>
#include <string_view>

#include "app_config.hpp"

namespace config_store {

class Storage {
public:
    enum class ReadStatus { Ok, NotFound, TooLarge, Error };
    struct ReadResult {
        ReadStatus status = ReadStatus::Error;
        int code = 0;  // underlying error code (esp_err_t on the target), 0 when not applicable
    };

    virtual ~Storage() = default;

    // Reads the stored blob into `out`. A blob longer than max_bytes is reported as TooLarge without reading it.
    virtual ReadResult read(std::string &out, std::size_t max_bytes) = 0;
    // nvs_set_blob(): 0 on success, otherwise the error code. Not durable until commit().
    virtual int write(std::string_view data) = 0;
    // nvs_commit(): 0 on success, otherwise the error code.
    virtual int commit() = 0;
};

enum class SaveStatus {
    Saved,         // written and committed
    Unchanged,     // the normalized configuration equals the stored bytes: nothing was written
    Invalid,       // rejected by app_config::parse(): storage was not touched
    WriteFailed,   // write() failed; commit() was not called
    CommitFailed,  // write() succeeded but commit() failed
};

struct SaveResult {
    SaveStatus status = SaveStatus::Invalid;
    std::string message;     // validation error or failure text; for a failed write the stored state is not promised
    int code = 0;            // storage error code for WriteFailed / CommitFailed
    std::string normalized;  // the normalized JSON for Saved / Unchanged
};

struct LoadResult {
    app_config::Configuration config;  // the stored configuration, or the safe empty one
    bool from_store = false;
    std::string reason;  // why the safe empty configuration is used; empty when from_store
};

struct StoredResult {
    bool ok = false;
    std::string json;
    std::string reason;
};

class ConfigStore {
public:
    explicit ConfigStore(Storage &storage) : storage_(storage), active_(app_config::empty_configuration()) {}

    // Startup: re-validates the stored blob with app_config::parse(). Missing, unreadable, oversized or invalid data gives the
    // safe empty configuration and a reason for the caller to log; stored data is never modified or erased. Sets active().
    LoadResult load();

    // Read and validate stored configuration without changing active().
    StoredResult read_stored();

    // Validates `json` first, then writes the normalized text unless it equals the stored bytes. Success only after
    // write() and commit() both succeeded. Never changes active(): a new configuration takes effect after a reboot.
    SaveResult save(std::string_view json);

    // The configuration chosen at startup by load(); independent of the stored one.
    const app_config::Configuration &active() const { return active_; }

private:
    Storage &storage_;
    app_config::Configuration active_;
};

}  // namespace config_store

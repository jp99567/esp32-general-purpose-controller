#pragma once

// Target-only NVS implementation of config_store::Storage (DECISIONS.md C-043). One blob under a key in one namespace of the
// existing "nvs" partition. Nothing here erases a key, a namespace or the partition.

#include <cstdint>

#include "config_store.hpp"
#include "esp_err.h"

namespace config_store {

inline constexpr const char *kNamespace = "app_cfg";  // NVS names are at most 15 characters
inline constexpr const char *kKey = "config";

// nvs_flash_init() WITHOUT the erase-and-retry that the SDK examples do: on ESP_ERR_NVS_NO_FREE_PAGES or
// ESP_ERR_NVS_NEW_VERSION_FOUND the error is returned and the partition is left untouched (existing data is preserved).
// The caller logs the error and continues with the safe empty configuration: later reads then report an error.
esp_err_t init_nvs_preserving();

class NvsStorage : public Storage {
public:
    NvsStorage(const char *ns = kNamespace, const char *key = kKey) : ns_(ns), key_(key) {}
    ~NvsStorage() override;

    ReadResult read(std::string &out, std::size_t max_bytes) override;
    int write(std::string_view data) override;
    int commit() override;

private:
    void close_pending();

    const char *ns_;
    const char *key_;
    uint32_t handle_ = 0;  // nvs_handle_t of a write() waiting for commit()
    bool open_ = false;
};

}  // namespace config_store

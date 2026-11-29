#include "nvs_storage.hpp"

#include "nvs.h"
#include "nvs_flash.h"

namespace config_store {

esp_err_t init_nvs_preserving() { return nvs_flash_init(); }

NvsStorage::~NvsStorage() { close_pending(); }

void NvsStorage::close_pending()
{
    if (open_) {
        nvs_close(handle_);
        open_ = false;
    }
}

Storage::ReadResult NvsStorage::read(std::string &out, std::size_t max_bytes)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(ns_, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {  // the namespace does not exist yet
        return {ReadStatus::NotFound, 0};
    }
    if (err != ESP_OK) {
        return {ReadStatus::Error, static_cast<int>(err)};
    }

    size_t length = 0;
    err = nvs_get_blob(handle, key_, nullptr, &length);  // size query only
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return {ReadStatus::NotFound, 0};
    }
    if (err != ESP_OK) {
        nvs_close(handle);
        return {ReadStatus::Error, static_cast<int>(err)};
    }
    if (length > max_bytes) {  // never allocate by the stored size
        nvs_close(handle);
        return {ReadStatus::TooLarge, 0};
    }
    out.assign(length, '\0');
    if (length > 0) {
        err = nvs_get_blob(handle, key_, out.data(), &length);
    }
    nvs_close(handle);
    if (err != ESP_OK) {
        out.clear();
        return {ReadStatus::Error, static_cast<int>(err)};
    }
    out.resize(length);
    return {ReadStatus::Ok, 0};
}

int NvsStorage::write(std::string_view data)
{
    close_pending();
    esp_err_t err = nvs_open(ns_, NVS_READWRITE, &handle_);
    if (err != ESP_OK) {
        return static_cast<int>(err);
    }
    open_ = true;
    err = nvs_set_blob(handle_, key_, data.data(), data.size());
    if (err != ESP_OK) {
        close_pending();
        return static_cast<int>(err);
    }
    return 0;
}

int NvsStorage::commit()
{
    if (!open_) {
        return static_cast<int>(ESP_ERR_INVALID_STATE);
    }
    const esp_err_t err = nvs_commit(handle_);
    close_pending();
    return static_cast<int>(err);
}

}  // namespace config_store

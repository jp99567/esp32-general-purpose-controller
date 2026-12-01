// M1.6 target checks (TASKS.md M1.6, DECISIONS.md OQ-025). Prints lines starting with "M16 " for the record.
//   Check 1: save a valid configuration, reboot, read it back (namespace "m16_cfg", key "config", same code path as the product).
//   Check 2: OQ-025, two distinct 8,192-byte blobs alternated under ONE temporary key in namespace "m16_test", with commit and
//            read-back after every replacement; run once as found and once with stand-in "other data" in namespace "m16_other".
// Nothing outside the namespaces m16_cfg, m16_test and m16_other is written or erased. No erase of the partition, ever.

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "app_config.hpp"
#include "config_store.hpp"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "nvs_storage.hpp"


static const char *TAG = "M16";

// 15 ms rounds up to 20; median_length 4 is normalized to 5. Both PWM pins use one shared clock, with independent duties.
static const char kInput[] =
    R"({"version":1,"scan_interval_ms":15,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D34":{"function":"adc","name":"m16_adc","median_length":4,"average_length":10,"threshold":3},)"
    R"("D18":{"function":"digital_input","name":"m16_in","debounce_scans":3,"pull":"up"},)"
    R"("D25":{"function":"pwm","name":"pwm0","initial_value":0},"D26":{"function":"pwm","name":"pwm1","initial_value":512}}})";
// A different valid configuration, saved first so that the check-1 save is a real write and not "unchanged".
static const char kPrime[] = R"({"version":1,"scan_interval_ms":30,"pins":{}})";

#if CONFIG_M16_OQ025_STRESS
constexpr size_t kBlobSize = 8192;
constexpr int kReplacements = 100;
#endif

static void print_stats(const char *label)
{
    nvs_stats_t st;
    const esp_err_t err = nvs_get_stats(nullptr, &st);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "M16 STATS %s: nvs_get_stats failed: %s", label, esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "M16 STATS %s: used=%u free=%u available=%u total=%u namespaces=%u", label, (unsigned)st.used_entries,
             (unsigned)st.free_entries, (unsigned)st.available_entries, (unsigned)st.total_entries, (unsigned)st.namespace_count);
}

static void list_entries(const char *label)
{
    nvs_iterator_t it = nullptr;
    esp_err_t res = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it);
    unsigned count = 0;
    while (res == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        ESP_LOGI(TAG, "M16 ENTRY %s: %s/%s type=0x%02x", label, info.namespace_name, info.key, (unsigned)info.type);
        ++count;
        res = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    ESP_LOGI(TAG, "M16 ENTRIES %s: %u entries listed", label, count);
}

#if CONFIG_M16_OQ025_STRESS
static void fill_blob(uint8_t *buffer, int which)
{
    for (size_t i = 0; i < kBlobSize; ++i) {
        buffer[i] = which == 0 ? static_cast<uint8_t>(i * 31u + 7u) : static_cast<uint8_t>(~(i * 17u + 3u));
    }
}

static bool oq025_fail(const char *label, int replacement, const char *step, esp_err_t err, nvs_handle_t handle)
{
    ESP_LOGE(TAG, "M16 OQ025 %s FAIL at replacement %d: %s -> %s (0x%x)", label, replacement, step, esp_err_to_name(err), (unsigned)err);
    print_stats("OQ025 at failure");
    nvs_close(handle);
    return false;
}

static bool run_oq025(const char *label)
{
    uint8_t *expected = static_cast<uint8_t *>(malloc(kBlobSize));
    uint8_t *readback = static_cast<uint8_t *>(malloc(kBlobSize));
    if (expected == nullptr || readback == nullptr) {
        ESP_LOGE(TAG, "M16 OQ025 %s: out of memory for the test buffers", label);
        free(expected);
        free(readback);
        return false;
    }
    fill_blob(expected, 0);
    fill_blob(readback, 1);
    const bool distinct = memcmp(expected, readback, kBlobSize) != 0;
    ESP_LOGI(TAG, "M16 OQ025 %s: blob A and blob B are %s", label, distinct ? "distinct" : "IDENTICAL (invalid test)");

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open("m16_test", NVS_READWRITE, &handle);
    if (err != ESP_OK || !distinct) {
        ESP_LOGE(TAG, "M16 OQ025 %s: cannot start (%s)", label, esp_err_to_name(err));
        free(expected);
        free(readback);
        return false;
    }

    char stage[64];
    snprintf(stage, sizeof(stage), "OQ025 %s BEFORE", label);
    print_stats(stage);
    size_t min_available = SIZE_MAX;
    bool ok = true;
    int done = 0;
    for (int i = 1; i <= kReplacements && ok; ++i) {
        fill_blob(expected, (i - 1) % 2);
        err = nvs_set_blob(handle, "blob", expected, kBlobSize);
        if (err != ESP_OK) {
            ok = oq025_fail(label, i, "nvs_set_blob", err, handle);
            break;
        }
        err = nvs_commit(handle);
        if (err != ESP_OK) {
            ok = oq025_fail(label, i, "nvs_commit", err, handle);
            break;
        }
        size_t length = 0;
        err = nvs_get_blob(handle, "blob", nullptr, &length);
        if (err != ESP_OK || length != kBlobSize) {
            ok = oq025_fail(label, i, "nvs_get_blob (length)", err != ESP_OK ? err : ESP_ERR_INVALID_SIZE, handle);
            break;
        }
        err = nvs_get_blob(handle, "blob", readback, &length);
        if (err != ESP_OK) {
            ok = oq025_fail(label, i, "nvs_get_blob (read)", err, handle);
            break;
        }
        if (memcmp(expected, readback, kBlobSize) != 0) {
            ok = oq025_fail(label, i, "read-back comparison", ESP_ERR_INVALID_RESPONSE, handle);
            break;
        }
        nvs_stats_t st;
        if (nvs_get_stats(nullptr, &st) == ESP_OK && st.available_entries < min_available) {
            min_available = st.available_entries;
        }
        done = i;
        if (i % 10 == 0) {
            vTaskDelay(1);  // let the idle task run
        }
    }
    free(expected);
    free(readback);
    if (!ok) {
        return false;  // the test key is left in place for diagnosis; nothing else is touched
    }
    snprintf(stage, sizeof(stage), "OQ025 %s AFTER", label);
    print_stats(stage);
    ESP_LOGI(TAG, "M16 OQ025 %s PASS: %d replacements (alternating A,B; each committed and read back identical); minimum available_entries seen: %u",
             label, done, (unsigned)min_available);
    nvs_erase_key(handle, "blob");  // remove only the temporary key
    nvs_commit(handle);
    nvs_close(handle);
    snprintf(stage, sizeof(stage), "OQ025 %s AFTER CLEANUP", label);
    print_stats(stage);
    return true;
}

#endif  // CONFIG_M16_OQ025_STRESS

#if CONFIG_M16_OQ025_STRESS
// Stand-in for other data in the partition (NOT real Wi-Fi/PHY/MQTT data): one 2,048-byte blob and six integers.
static bool write_stand_in()
{
    nvs_handle_t handle = 0;
    if (nvs_open("m16_other", NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    static uint8_t filler[2048];
    memset(filler, 0x5A, sizeof(filler));
    bool ok = nvs_set_blob(handle, "standin_blob", filler, sizeof(filler)) == ESP_OK;
    for (uint32_t i = 0; i < 6 && ok; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "k%u", (unsigned)i);
        ok = nvs_set_u32(handle, key, i) == ESP_OK;
    }
    ok = ok && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return ok;
}

static void remove_stand_in()
{
    nvs_handle_t handle = 0;
    if (nvs_open("m16_other", NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_all(handle);  // only the namespace created above
        nvs_commit(handle);
        nvs_close(handle);
    }
}
#endif  // CONFIG_M16_OQ025_STRESS

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "M16 START (reset reason %d)", (int)esp_reset_reason());

    const esp_err_t init = config_store::init_nvs_preserving();  // never erases
    if (init != ESP_OK) {
        ESP_LOGE(TAG, "M16 FAIL: NVS init failed: %s; nothing was erased, stopping", esp_err_to_name(init));
        return;
    }
    list_entries("at start");
    print_stats("at start");

    // ---- Check 1: save, reboot, read back ----
    config_store::NvsStorage storage("m16_cfg", "config");
    config_store::ConfigStore store(storage);
    const app_config::ParseResult expected = app_config::parse(kInput);
    if (!expected.ok) {
        ESP_LOGE(TAG, "M16 FAIL: the test configuration is invalid: %s", expected.error.c_str());
        return;
    }
    bool check1 = false;
    if (esp_reset_reason() == ESP_RST_SW) {
        const config_store::LoadResult loaded = store.load();
        const std::optional<std::string> stored = app_config::serialize(loaded.config);
        check1 = loaded.from_store && stored && *stored == expected.normalized;
        if (check1) {
            ESP_LOGI(TAG, "M16 CHECK1 PASS: after the software reboot the stored configuration was read back and equals the normalized text");
            ESP_LOGI(TAG, "M16 CHECK1 text: %s", stored->c_str());
        } else {
            ESP_LOGE(TAG, "M16 CHECK1 FAIL: from_store=%d reason='%s'", (int)loaded.from_store, loaded.reason.c_str());
        }
    } else {
        const config_store::SaveResult prime = store.save(kPrime);
        ESP_LOGI(TAG, "M16 CHECK1 prime save: status=%d code=%d %s", (int)prime.status, prime.code, prime.message.c_str());
        const config_store::SaveResult saved = store.save(kInput);
        ESP_LOGI(TAG, "M16 CHECK1 save: status=%d code=%d %s", (int)saved.status, saved.code, saved.message.c_str());
        if (saved.status == config_store::SaveStatus::Saved) {
            ESP_LOGI(TAG, "M16 CHECK1 saved; restarting in 1 s to read it back");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_restart();
        }
        ESP_LOGE(TAG, "M16 CHECK1 FAIL: the save did not report success");
    }

    // ---- Check 2: OQ-025 (opt-in: CONFIG_M16_OQ025_STRESS) ----
#if CONFIG_M16_OQ025_STRESS
    list_entries("before OQ025 (other NVS data present)");
    const bool as_found = run_oq025("as-found");
    bool with_stand_in = false;
    if (write_stand_in()) {
        list_entries("with stand-in data");
        with_stand_in = run_oq025("with-stand-in");
        remove_stand_in();
    } else {
        ESP_LOGE(TAG, "M16 OQ025: could not write the stand-in data");
    }
    list_entries("at end");
    print_stats("at end");
    ESP_LOGI(TAG, "M16 SUMMARY check1=%s oq025_as_found=%s oq025_with_stand_in=%s", check1 ? "PASS" : "FAIL", as_found ? "PASS" : "FAIL",
             with_stand_in ? "PASS" : "FAIL");
#else
    ESP_LOGI(TAG, "M16 OQ025 SKIPPED: the stress test is off (CONFIG_M16_OQ025_STRESS=n); no repeated replacements, no stand-in writes");
    ESP_LOGI(TAG, "M16 SUMMARY check1=%s oq025=SKIPPED", check1 ? "PASS" : "FAIL");
#endif
    ESP_LOGI(TAG, "M16 STACK main task: minimum free stack ever = %u bytes of 16384", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    ESP_LOGI(TAG, "M16 DONE");
}

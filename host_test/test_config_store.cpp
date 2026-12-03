#include "unity.h"

#include "config_store.hpp"

#include <string>
#include <vector>

using config_store::ConfigStore;
using config_store::SaveStatus;
using config_store::Storage;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

// Fake of the NVS boundary: models "written but not durable until commit", counts every call, injects failures.
class FakeStorage : public Storage {
public:
    bool has_blob = false;
    std::string durable;   // committed bytes
    std::string pending;   // written, not yet committed
    bool has_pending = false;

    int read_calls = 0, write_calls = 0, commit_calls = 0;
    std::vector<std::string> call_order;
    ReadStatus forced_read_status = ReadStatus::Ok;  // Ok = behave normally
    int forced_read_code = 0;
    int write_error = 0;
    int commit_error = 0;

    ReadResult read(std::string &out, std::size_t max_bytes) override
    {
        ++read_calls;
        call_order.push_back("read");
        if (forced_read_status != ReadStatus::Ok) {
            return {forced_read_status, forced_read_code};
        }
        if (!has_blob) {
            return {ReadStatus::NotFound, 0};
        }
        if (durable.size() > max_bytes) {
            return {ReadStatus::TooLarge, 0};
        }
        out = durable;
        return {ReadStatus::Ok, 0};
    }
    int write(std::string_view data) override
    {
        ++write_calls;
        call_order.push_back("write");
        if (write_error != 0) {
            return write_error;
        }
        pending.assign(data);
        has_pending = true;
        return 0;
    }
    int commit() override
    {
        ++commit_calls;
        call_order.push_back("commit");
        if (commit_error != 0) {
            has_pending = false;  // the uncommitted write is dropped
            return commit_error;
        }
        if (has_pending) {
            durable = pending;
            has_blob = true;
            has_pending = false;
        }
        return 0;
    }
    void put(const std::string &bytes)  // pre-load stored data, as left by an earlier boot
    {
        durable = bytes;
        has_blob = true;
    }
    int total_calls() const { return read_calls + write_calls + commit_calls; }
};

std::string doc_with_pin(const std::string &name, const std::string &interval = "10")
{
    return "{\"version\":1,\"scan_interval_ms\":" + interval + ",\"pins\":{\"D18\":{\"function\":\"digital_input\",\"name\":\"" + name +
           "\",\"debounce_scans\":3}}}";
}

const std::string kNormalizedA =
    R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{"D18":{"function":"digital_input","name":"a","debounce_scans":3,"pull":"none"}}})";

}  // namespace

static void test_save_writes_the_normalized_json_then_commits(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    const auto r = store.save(doc_with_pin("a"));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(r.status));
    TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), r.normalized.c_str());
    TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), fake.durable.c_str());  // the normalized text, not the input
    TEST_ASSERT_EQUAL_INT(1, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(1, fake.commit_calls);
    TEST_ASSERT_EQUAL_STRING("write", fake.call_order[fake.call_order.size() - 2].c_str());  // write, then commit
    TEST_ASSERT_EQUAL_STRING("commit", fake.call_order.back().c_str());
}

static void test_invalid_update_preserves_stored_data_and_never_touches_storage(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));
    const int calls_before = fake.total_calls();
    const std::string stored_before = fake.durable;

    for (const std::string &bad : {std::string("not json"), std::string(R"({"version":1,"scan_interval_ms":10})"),
                                   std::string(R"({"version":1,"scan_interval_ms":10,"pins":{"D2":{"function":"digital_output","name":"x"}}})"),
                                   std::string(9000, ' '), std::string()}) {
        const auto r = store.save(bad);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Invalid), static_cast<int>(r.status));
        TEST_ASSERT_FALSE(r.message.empty());
        TEST_ASSERT_TRUE(r.normalized.empty());
        TEST_ASSERT_EQUAL_INT(0, r.code);
    }
    TEST_ASSERT_EQUAL_INT(calls_before, fake.total_calls());  // no read, write or commit at all
    TEST_ASSERT_EQUAL_STRING(stored_before.c_str(), fake.durable.c_str());
}

static void test_identical_update_is_skipped_without_a_write_or_commit(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));
    TEST_ASSERT_EQUAL_INT(1, fake.write_calls);

    // The same text, and differently written input that normalizes to the same bytes (spacing, key order, fractions).
    const std::string same_but_formatted =
        R"(  {"pins":{"D18":{"pull":"none","debounce_scans":3.9,"name":"a","function":"digital_input"}},"scan_interval_ms":7,"version":1}  )";
    for (const std::string &input : {doc_with_pin("a"), same_but_formatted}) {
        const auto r = store.save(input);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Unchanged), static_cast<int>(r.status));
        TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), r.normalized.c_str());
    }
    TEST_ASSERT_EQUAL_INT(1, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(1, fake.commit_calls);

    // A real change is written again.
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("b")).status));
    TEST_ASSERT_EQUAL_INT(2, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(2, fake.commit_calls);
}

static void test_write_failure_is_reported_and_commit_is_not_attempted(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    fake.write_error = 0x1105;
    const auto r = store.save(doc_with_pin("a"));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::WriteFailed), static_cast<int>(r.status));
    TEST_ASSERT_EQUAL_INT(0x1105, r.code);
    TEST_ASSERT_TRUE(r.message.find("writing") != std::string::npos);
    TEST_ASSERT_TRUE(r.message.find("not guaranteed") != std::string::npos);  // no promise about what remains stored
    TEST_ASSERT_EQUAL_INT(1, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(0, fake.commit_calls);
    // A later attempt after the fault is cleared succeeds.
    fake.write_error = 0;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));
}

static void test_commit_failure_is_reported_and_never_as_success(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    fake.commit_error = 0x1106;
    const auto r = store.save(doc_with_pin("a"));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::CommitFailed), static_cast<int>(r.status));
    TEST_ASSERT_EQUAL_INT(0x1106, r.code);
    TEST_ASSERT_TRUE(r.message.find("committing") != std::string::npos);
    TEST_ASSERT_EQUAL_INT(1, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(1, fake.commit_calls);
    TEST_ASSERT_FALSE(r.message.find("saved") != std::string::npos);
    // The retry is not wrongly skipped as "unchanged": nothing durable was stored.
    fake.commit_error = 0;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));
}

static void test_unreadable_or_oversized_stored_blob_does_not_block_a_save(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    fake.forced_read_status = Storage::ReadStatus::Error;
    fake.forced_read_code = 0x2201;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));

    fake.forced_read_status = Storage::ReadStatus::TooLarge;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store.save(doc_with_pin("a")).status));

    FakeStorage garbage;  // an invalid stored blob is replaced by a valid save
    garbage.put("{broken");
    ConfigStore store2(garbage);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(store2.save(doc_with_pin("a")).status));
    TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), garbage.durable.c_str());
}

static void test_startup_with_nothing_stored_uses_the_empty_configuration(void)
{
    FakeStorage fake;
    ConfigStore store(fake);
    const auto r = store.load();
    TEST_ASSERT_FALSE(r.from_store);
    TEST_ASSERT_EQUAL_STRING("no stored configuration", r.reason.c_str());
    TEST_ASSERT_EQUAL_UINT32(10u, r.config.scan_interval_ms);
    for (const auto &p : r.config.pins) {
        TEST_ASSERT_FALSE(p.used);
    }
    TEST_ASSERT_EQUAL_STRING(R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{}})",
                             app_config::serialize(store.active())->c_str());
    TEST_ASSERT_EQUAL_INT(0, fake.write_calls);
    TEST_ASSERT_EQUAL_INT(0, fake.commit_calls);
}

static void test_startup_fallback_preserves_missing_unreadable_and_invalid_stored_data(void)
{
    struct Case {
        const char *name;
        std::string blob;
        Storage::ReadStatus forced;
        const char *reason_contains;
    };
    const Case cases[] = {
        {"garbage", "{not json", Storage::ReadStatus::Ok, "stored configuration is invalid"},
        {"empty blob", "", Storage::ReadStatus::Ok, "stored configuration is invalid"},
        {"reserved pin", R"({"version":1,"scan_interval_ms":10,"pins":{"D12":{"function":"pwm","name":"x"}}})", Storage::ReadStatus::Ok,
         "D12 is a reserved boot-strapping pin"},
        {"legacy PWM", R"({"version":1,"scan_interval_ms":10,"pins":{"D25":{"function":"pwm","name":"p","frequency_hz":1000,"resolution_bits":10}}})",
         Storage::ReadStatus::Ok, "unknown field 'frequency_hz'"},
        {"wrong version", R"({"version":2,"scan_interval_ms":10,"pins":{}})", Storage::ReadStatus::Ok, "unsupported version"},
        {"unreadable", kNormalizedA, Storage::ReadStatus::Error, "could not be read (error 4097)"},
        {"too large", kNormalizedA, Storage::ReadStatus::TooLarge, "larger than 8192 bytes"},
    };
    for (const Case &c : cases) {
        FakeStorage fake;
        fake.put(c.blob);
        fake.forced_read_status = c.forced;
        fake.forced_read_code = 0x1001;
        ConfigStore store(fake);
        const auto r = store.load();
        TEST_ASSERT_FALSE_MESSAGE(r.from_store, c.name);
        TEST_ASSERT_TRUE_MESSAGE(r.reason.find(c.reason_contains) != std::string::npos, (std::string(c.name) + ": " + r.reason).c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(10u, r.config.scan_interval_ms, c.name);
        for (const auto &p : r.config.pins) {
            TEST_ASSERT_FALSE_MESSAGE(p.used, c.name);
        }
        // Preserved for diagnosis: nothing written, committed or replaced.
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, fake.write_calls, c.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, fake.commit_calls, c.name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.blob.c_str(), fake.durable.c_str(), c.name);
    }
}

static void test_startup_loads_a_valid_stored_configuration_and_revalidates_it(void)
{
    FakeStorage fake;
    // Hand-written (not normalized) but valid: it is accepted through the normal validation and left byte-for-byte untouched.
    const std::string hand_written = "  " + doc_with_pin("a", "15") + "\n";
    fake.put(hand_written);
    ConfigStore store(fake);
    const auto r = store.load();
    TEST_ASSERT_TRUE_MESSAGE(r.from_store, r.reason.c_str());
    TEST_ASSERT_TRUE(r.reason.empty());
    TEST_ASSERT_EQUAL_UINT32(20u, r.config.scan_interval_ms);  // the effective (rounded) interval
    TEST_ASSERT_EQUAL_UINT32(20u, store.active().scan_interval_ms);
    TEST_ASSERT_EQUAL_STRING(hand_written.c_str(), fake.durable.c_str());
    TEST_ASSERT_EQUAL_INT(0, fake.write_calls);
}

static void test_successful_save_leaves_the_active_configuration_unchanged_until_reboot(void)
{
    FakeStorage fake;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(ConfigStore(fake).save(doc_with_pin("a", "10")).status));

    ConfigStore store(fake);
    TEST_ASSERT_TRUE(store.load().from_store);  // boot 1: active = A (10 ms, pin "a")
    TEST_ASSERT_EQUAL_UINT32(10u, store.active().scan_interval_ms);
    const std::string active_before = *app_config::serialize(store.active());

    const auto saved = store.save(doc_with_pin("b", "50"));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(saved.status));
    TEST_ASSERT_TRUE(saved.message.find("after a reboot") != std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(10u, store.active().scan_interval_ms);  // unchanged
    TEST_ASSERT_EQUAL_STRING(active_before.c_str(), app_config::serialize(store.active())->c_str());

    ConfigStore after_reboot(fake);  // boot 2 over the same storage
    const auto loaded = after_reboot.load();
    TEST_ASSERT_TRUE(loaded.from_store);
    TEST_ASSERT_EQUAL_UINT32(50u, after_reboot.active().scan_interval_ms);
    TEST_ASSERT_EQUAL_STRING(saved.normalized.c_str(), app_config::serialize(after_reboot.active())->c_str());
}

static void test_failed_save_leaves_active_and_the_durable_blob_as_they_were(void)
{
    FakeStorage fake;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::Saved), static_cast<int>(ConfigStore(fake).save(doc_with_pin("a")).status));
    ConfigStore store(fake);
    TEST_ASSERT_TRUE(store.load().from_store);
    fake.commit_error = 7;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(SaveStatus::CommitFailed), static_cast<int>(store.save(doc_with_pin("b")).status));
    TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), app_config::serialize(store.active())->c_str());
    TEST_ASSERT_EQUAL_STRING(kNormalizedA.c_str(), fake.durable.c_str());  // in this fake, the uncommitted write was dropped
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_save_writes_the_normalized_json_then_commits);
    RUN_TEST(test_invalid_update_preserves_stored_data_and_never_touches_storage);
    RUN_TEST(test_identical_update_is_skipped_without_a_write_or_commit);
    RUN_TEST(test_write_failure_is_reported_and_commit_is_not_attempted);
    RUN_TEST(test_commit_failure_is_reported_and_never_as_success);
    RUN_TEST(test_unreadable_or_oversized_stored_blob_does_not_block_a_save);
    RUN_TEST(test_startup_with_nothing_stored_uses_the_empty_configuration);
    RUN_TEST(test_startup_fallback_preserves_missing_unreadable_and_invalid_stored_data);
    RUN_TEST(test_startup_loads_a_valid_stored_configuration_and_revalidates_it);
    RUN_TEST(test_successful_save_leaves_the_active_configuration_unchanged_until_reboot);
    RUN_TEST(test_failed_save_leaves_active_and_the_durable_blob_as_they_were);
    return UNITY_END();
}

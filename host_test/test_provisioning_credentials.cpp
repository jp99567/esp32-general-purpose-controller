#include "unity.h"
#include "../main/provisioning_credentials.hpp"

#include <string>

namespace {
class Storage : public config_store::Storage {
public:
    std::string stored;
    std::string pending;
    int writes = 0;
    bool fail_write = false;
    bool fail_commit = false;
    ReadResult read(std::string &out, size_t max) override
    {
        if (stored.empty()) return {ReadStatus::NotFound, 0};
        if (stored.size() > max) return {ReadStatus::TooLarge, 0};
        out = stored;
        return {ReadStatus::Ok, 0};
    }
    int write(std::string_view value) override
    {
        ++writes;
        if (fail_write) return 1;
        pending.assign(value);
        return 0;
    }
    int commit() override
    {
        if (fail_commit) return 1;
        stored = pending;
        return 0;
    }
};

void test_credentials()
{
    using namespace provisioning_credentials;
    Storage storage;
    Credentials credentials{};
    TEST_ASSERT_FALSE(load(storage, credentials));
    const std::string input = std::string(salt_size * 2, '1') + std::string(verifier_size * 2, '2');
    TEST_ASSERT_TRUE(save(storage, input));
    TEST_ASSERT_TRUE(load(storage, credentials));
    TEST_ASSERT_EQUAL_HEX8(0x11, credentials[0]);
    TEST_ASSERT_EQUAL_HEX8(0x22, credentials[salt_size]);
    const auto previous = storage.stored;
    TEST_ASSERT_FALSE(save(storage, input.substr(1)));
    TEST_ASSERT_FALSE(save(storage, input + "00"));
    TEST_ASSERT_FALSE(save(storage, std::string(salt_size * 2, '0') + input.substr(salt_size * 2)));
    TEST_ASSERT_FALSE(save(storage, std::string(salt_size * 2, '1') + std::string(verifier_size * 2, 'f')));
    auto invalid = input;
    invalid[50] = 'z';
    TEST_ASSERT_FALSE(save(storage, invalid));
    TEST_ASSERT_EQUAL_INT(1, storage.writes);
    TEST_ASSERT_EQUAL_STRING_LEN(previous.data(), storage.stored.data(), previous.size());
    storage.fail_write = true;
    TEST_ASSERT_FALSE(save(storage, input));
    storage.fail_write = false;
    storage.fail_commit = true;
    TEST_ASSERT_FALSE(save(storage, input));
    storage.stored.assign(blob_size, '\0');
    TEST_ASSERT_FALSE(load(storage, credentials));
    storage.stored.assign(blob_size + 1, 'x');
    TEST_ASSERT_FALSE(load(storage, credentials));
}
}

extern "C" void setUp() {}
extern "C" void tearDown() {}
int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_credentials);
    return UNITY_END();
}

#pragma once

#include "config_store.hpp"

#include <array>
#include <string_view>

namespace provisioning_credentials {
inline constexpr size_t salt_size = 16;
inline constexpr size_t verifier_size = 384;
inline constexpr size_t blob_size = salt_size + verifier_size;
using Credentials = std::array<char, blob_size>;

bool decode(std::string_view text, Credentials &out);
bool valid(const Credentials &credentials);
bool load(config_store::Storage &storage, Credentials &out);
bool save(config_store::Storage &storage, std::string_view text);
}

#include "provisioning_credentials.hpp"

#include <cstring>
#include <string>

namespace provisioning_credentials {
namespace {
// RFC 5054 3072-bit group used by the pinned client and protocomm.
constexpr char group[] =
    "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E"
    "3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE"
    "9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB9ED5290770"
    "96966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF69558171839"
    "95497CEA956AE515D2261898FA051015728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6"
    "E1E4C7ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D87602733EC86A64521F2B18177B200CBBE117577A615D6C77"
    "0988C0BAD946E208E24FA074E5AB3143DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";
static_assert(sizeof(group) == verifier_size * 2 + 1);
int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
}

bool valid(const Credentials &credentials)
{
    bool salt_nonzero = false;
    for (size_t i = 0; i < salt_size; ++i) salt_nonzero |= credentials[i] != 0;
    if (!salt_nonzero || credentials[salt_size] == 0) return false;
    for (size_t i = 0; i < verifier_size; ++i) {
        const unsigned byte = static_cast<unsigned char>(credentials[salt_size + i]);
        const unsigned n = static_cast<unsigned>(nibble(group[2 * i]) * 16 + nibble(group[2 * i + 1]));
        if (byte != n) return byte < n;
    }
    return false;
}

bool decode(std::string_view text, Credentials &out)
{
    if (text.size() != blob_size * 2) return false;
    Credentials result{};
    for (size_t i = 0; i < blob_size; ++i) {
        const int hi = nibble(text[i * 2]), lo = nibble(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        result[i] = static_cast<char>(hi * 16 + lo);
    }
    if (!valid(result)) return false;
    out = result;
    return true;
}

bool load(config_store::Storage &storage, Credentials &out)
{
    std::string blob;
    if (storage.read(blob, blob_size).status != config_store::Storage::ReadStatus::Ok || blob.size() != blob_size)
        return false;
    Credentials result;
    std::memcpy(result.data(), blob.data(), blob_size);
    if (!valid(result)) return false;
    out = result;
    return true;
}

bool save(config_store::Storage &storage, std::string_view text)
{
    Credentials result{};
    if (!decode(text, result)) return false;
    return storage.write({result.data(), result.size()}) == 0 && storage.commit() == 0;
}
}

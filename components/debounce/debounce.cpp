#include "debounce.hpp"

namespace debounce {

Debounce::Debounce(uint32_t required_scans) : required_(required_scans) {}

bool Debounce::update(bool raw)
{
    if (raw == state_) {
        count_ = 0;  // no differing candidate pending
        return false;
    }
    if (count_ < required_) {
        ++count_;  // saturates at required_
    }
    if (count_ < required_) {
        return false;
    }
    state_ = raw;
    count_ = 0;
    return true;
}

}  // namespace debounce

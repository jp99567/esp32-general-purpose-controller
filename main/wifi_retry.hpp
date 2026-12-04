#pragma once

#include <cstdint>

namespace wifi_lifecycle {
class Retry {
public:
    uint32_t next_seconds()
    {
        const uint32_t result = seconds_;
        seconds_ = seconds_ < 16 ? seconds_ * 2 : 30;
        return result;
    }
    void reset() { seconds_ = 1; }

private:
    uint32_t seconds_ = 1;
};
}

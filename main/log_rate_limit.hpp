#pragma once

#include <cstdint>

class LogRateLimit {
public:
    bool allow(uint32_t now, uint32_t interval)
    {
        if (!seen_ || static_cast<uint32_t>(now - last_) >= interval) {
            seen_ = true;
            last_ = now;
            return true;
        }
        return false;
    }

private:
    uint32_t last_ = 0;
    bool seen_ = false;
};

#pragma once

#include <cstddef>
#include <cstring>

namespace mqtt_fragment {

// One callback-owned buffer; its consumer must finish before another begin().
template <std::size_t Capacity>
class Buffer {
public:
    enum class Result { More, Complete, Invalid };

    Result begin(int total, std::size_t limit, const char *data, int length)
    {
        active_ = false;
        size_ = 0;
        if (total < 0 || static_cast<std::size_t>(total) > limit ||
            static_cast<std::size_t>(total) > Capacity) return Result::Invalid;
        total_ = static_cast<std::size_t>(total);
        active_ = true;
        return append(total, 0, data, length);
    }

    Result append(int total, int offset, const char *data, int length)
    {
        if (!active_ || total < 0 || offset < 0 || length < 0 ||
            static_cast<std::size_t>(total) != total_ ||
            static_cast<std::size_t>(offset) != size_ ||
            static_cast<std::size_t>(length) > total_ - size_ ||
            (length > 0 && !data)) {
            active_ = false;
            return Result::Invalid;
        }
        if (length) std::memcpy(data_ + size_, data, static_cast<std::size_t>(length));
        size_ += static_cast<std::size_t>(length);
        if (size_ != total_) return Result::More;
        data_[size_] = '\0';
        active_ = false;
        return Result::Complete;
    }

    const char *data() const { return data_; }
    std::size_t size() const { return size_; }
    void reset() { active_ = false; }

private:
    char data_[Capacity + 1]{};
    std::size_t total_ = 0;
    std::size_t size_ = 0;
    bool active_ = false;
};
}

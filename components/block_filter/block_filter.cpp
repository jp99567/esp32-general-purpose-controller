#include "block_filter.hpp"

#include <algorithm>

namespace block_filter {

BlockFilter::BlockFilter(uint8_t median_length, uint16_t average_length)
    : median_length_(median_length), average_length_(average_length)
{
}

bool BlockFilter::add_sample(uint16_t raw)
{
    samples_[samples_in_block_++] = raw;
    if (samples_in_block_ < median_length_) {
        return false;
    }
    samples_in_block_ = 0;

    uint16_t* const middle = samples_ + median_length_ / 2;
    std::nth_element(samples_, middle, samples_ + median_length_);

    // At most 65535 medians of at most 65535 each: the sum cannot exceed 2^32 - 1 (12-bit input: 268,365,825).
    sum_ += *middle;
    if (++medians_in_group_ < average_length_) {
        return false;
    }
    medians_in_group_ = 0;
    latest_ = static_cast<uint16_t>(sum_ / average_length_);
    sum_ = 0;
    return true;
}

}  // namespace block_filter

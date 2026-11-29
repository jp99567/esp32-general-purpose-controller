#include "publication.hpp"

namespace block_filter {

PublicationTracker::PublicationTracker(uint32_t threshold) : threshold_(threshold) {}

bool PublicationTracker::should_publish(uint16_t new_value) const
{
    const int64_t difference = static_cast<int64_t>(new_value) - static_cast<int64_t>(baseline_);
    const int64_t magnitude = difference < 0 ? -difference : difference;
    return magnitude > static_cast<int64_t>(threshold_);
}

}  // namespace block_filter

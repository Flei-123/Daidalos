// Ranges that are appended one after another and addressed by where they start.
#ifndef DAI_RANGE_STORE_HPP
#define DAI_RANGE_STORE_HPP

#include <algorithm>
#include <cstddef>
#include <vector>

namespace dai {

/* Like one long vector, but each range is an allocation of its own: appending never copies
 * what is already there. One vector for a scene's geometry cost 150 ms in a single picture
 * each time it grew. Only a range as a whole is contiguous. */
template <class T>
class RangeStore {
public:
    size_t size() const { return size_; }

    void append(size_t count) {
        starts_.push_back(size_);
        ranges_.emplace_back(count);
        size_ += count;
    }

    void drop_last() {
        size_ = starts_.back();
        starts_.pop_back();
        ranges_.pop_back();
    }

    // `start`: where a range begins, size() before it was appended.
    T *at(size_t start) { return ranges_[index_of(start)].data(); }
    const T *at(size_t start) const { return ranges_[index_of(start)].data(); }

private:
    size_t index_of(size_t start) const {
        return (size_t)(std::lower_bound(starts_.begin(), starts_.end(), start) - starts_.begin());
    }

    std::vector<size_t> starts_;
    std::vector<std::vector<T>> ranges_;    // moved, never copied, when the list grows
    size_t size_ = 0;
};

}  // namespace dai

#endif

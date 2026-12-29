// Finds motions by German or English words.
#ifndef DAI_MOTION_SEARCH_HPP
#define DAI_MOTION_SEARCH_HPP

#include "store.hpp"

namespace daimotion {

/* Best first, only entries that share at least one word with the query. */
std::vector<Entry> search(const std::vector<Entry> &library, const std::string &query, size_t limit);

} // namespace daimotion

#endif

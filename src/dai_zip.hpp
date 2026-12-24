// The smallest ZIP that is a ZIP: stored entries only, in memory.
//
// Method 0 is in the specification and every unzip reads it. Pictures do not
// shrink anyway, and a reader that never unpacks cannot be made to unpack a
// terabyte.
#ifndef DAI_ZIP_HPP
#define DAI_ZIP_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace daizip {

struct Member { std::string name, data; };

/* The same members give the same bytes: the time stamp is a constant. */
std::string build(const std::vector<Member> &members);

struct Entry {
    std::string    name;       /* as the archive says: never a path to write to */
    const uint8_t *data;       /* into the archive's own bytes; null when it is compressed */
    size_t         size;
};

/* Every entry, checked against its CRC. A damaged one fails the whole archive,
 * and `why` names it. */
bool read(const uint8_t *file, size_t size, std::vector<Entry> *out, std::string *why);

} // namespace daizip

#endif

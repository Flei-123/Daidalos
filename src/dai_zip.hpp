// The smallest ZIP that is a ZIP, in memory.
//
// It writes stored entries only: every unzip reads them and pictures do not
// shrink anyway. Reading never unpacks by itself; whoever wants a deflated entry
// says how large it may get, so no archive can unpack to a terabyte.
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
    const uint8_t *packed = nullptr;   /* a deflated entry, see unpack() */
    size_t         packed_size = 0;
    uint32_t       crc = 0;
};

/* Every entry, checked against its CRC. A damaged one fails the whole archive,
 * and `why` names it. */
bool read(const uint8_t *file, size_t size, std::vector<Entry> *out, std::string *why);

/* The bytes of an entry, stored or deflated. False when it is damaged, packed in
 * another way or larger than `limit`. */
bool unpack(const Entry &entry, size_t limit, std::vector<uint8_t> *out, std::string *why);

} // namespace daizip

#endif

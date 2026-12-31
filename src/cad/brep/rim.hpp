// Walking along the rim of a face of the soup.
#ifndef DAI_CAD_RIM_HPP
#define DAI_CAD_RIM_HPP

#include "soup.hpp"

#include <algorithm>
#include <utility>

namespace daicad {

/* The boundary edge of the same face that follows the boundary edge a -> b, found
 * by turning through the face's polygons around b. */
inline std::pair<int, int> next_rim(const Soup &soup, const std::vector<int> &face_of, int a, int b) {
    int poly = soup.owner.at(Soup::key(a, b));
    const int face = face_of[(size_t)poly];
    for (;;) {
        const std::vector<int> &v = soup.polygons[(size_t)poly].v;
        const size_t at = (size_t)(std::find(v.begin(), v.end(), b) - v.begin());
        const int c = v[(at + 1) % v.size()];
        const int other = soup.across(b, c);
        if (face_of[(size_t)other] != face) return { b, c };
        poly = other;
    }
}

}  // namespace daicad

#endif

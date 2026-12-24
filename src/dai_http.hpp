// One HTTP GET, for the updater and the asset library.
#ifndef DAI_HTTP_HPP
#define DAI_HTTP_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace daihttp {

struct Limits {
    unsigned timeout_ms = 60000;
    size_t   max_bytes = (size_t)1 << 30;
};

/* The whole body of a 200 answer, redirects followed. On failure `why` says
 * what went wrong, as far as the platform tells. */
bool get(const std::string &url, const Limits &limits, std::vector<uint8_t> *body, std::string *why);

} // namespace daihttp

#endif

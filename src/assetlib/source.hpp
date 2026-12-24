// A library of free assets on the net: what it is called, under which licence
// it gives its work away, and how to get one asset out of it.
#ifndef DAI_ASSETLIB_SOURCE_HPP
#define DAI_ASSETLIB_SOURCE_HPP

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace daiasset {

using Bytes = std::vector<uint8_t>;

/* How a source reaches the net; tests put their own in place. */
using Fetch = std::function<bool(const std::string &url, Bytes *body, std::string *why)>;
Fetch net_fetch();

enum class Kind { SURFACE, SKY };
const char *kind_name(Kind kind);
bool kind_from(const std::string &name, Kind *kind);

/* What a downloaded picture is for. ORM is occlusion, roughness and metallic in
 * red, green and blue, as the engine wants it. */
enum class Role { COLOR, NORMAL, ORM, OCCLUSION, ROUGHNESS, METALLIC, HEIGHT, SKY };

struct Map { Role role; Bytes file; };

struct Asset {
    std::string id, name, authors, page;
    Kind kind = Kind::SURFACE;
    double width_m = 0, height_m = 0;      /* what one repeat covers; 0 = the source does not say */
    std::vector<Map> maps;
};

struct Request {
    std::string id;
    int resolution_k = 2;                  /* thousands of pixels: 1, 2, 4 or 8 */
};

struct Hit { std::string id, name; };

struct Source {
    const char *name, *title, *home;
    const char *licence, *licence_url;     /* read on the source's own page */
    bool skies;                            /* offers skies this engine can read */
    bool (*search)(Kind kind, const std::string &words, size_t limit, const Fetch &fetch, std::vector<Hit> *hits,
                   std::string *why);
    bool (*download)(const Request &request, const Fetch &fetch, Asset *asset, std::string *why);
};

const std::vector<Source> &sources();
const Source *find_source(const std::string &name);

extern const Source POLY_HAVEN, AMBIENT_CG;

/* An id becomes part of a URL and of a path, so it is letters, digits, - and _. */
bool id_is_valid(const std::string &id);

} // namespace daiasset

#endif

// One asset from a source into a project: a material, a sky or a model, and the
// licence.
#ifndef DAI_ASSETLIB_INSTALL_HPP
#define DAI_ASSETLIB_INSTALL_HPP

#include "licences.hpp"
#include "model.hpp"

#include "../dai_hdr.hpp"

namespace daiasset {

struct Order {
    std::string source, id;
    int    resolution_k = 2;
    double tile_m = 0;         /* metres one repeat covers; 0 = as the source says */
    double relief_m = 0;       /* metres between height 0 and 1; 0 = measured from the normal map */
    size_t triangles = DEFAULT_TRIANGLES;   /* at most, per piece of a model */
    bool   graph = false;      /* also a .daitex, for model recipes and other graphs */
};
Order order_of(const Entry &entry);

struct Installed {
    Entry entry;
    daiimg::SkyLight light;                /* of a sky */
    std::vector<ModelReport> models;       /* of a model: one per piece */
    std::vector<std::string> warnings;
};

/* Everything goes into the asset's own folder, assets/library/<source>/<id>.
 * One that exists without being in the licence list is never touched. */
bool install(const std::string &project, const Order &order, const Fetch &fetch, Installed *out, std::string *why);

} // namespace daiasset

#endif

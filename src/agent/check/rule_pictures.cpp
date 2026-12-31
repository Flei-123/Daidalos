// A picture stretched over a long box: without `triplanar` one repeat covers a whole face,
// so on a road of 150 m every pebble becomes a stripe.
#include "rules.hpp"

#include "../text_file.hpp"

#include "dai_material.h"
#include "gputex/picture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace daicheck {
namespace {

const double MOST_STRETCH = 4;
const double LEAST_LENGTH = 3;              // metres; on a table leg nobody sees it

// Longer by shorter edge of what a face shows; 0 = nothing that could be stretched.
double picture_shape(const std::string &assets, const std::string &material) {
    dai_matfile m{};
    char error[160];
    std::string bytes, ignored;
    if (!dai_matfile_is_file(material.c_str()) ||
        dai_matfile_load(&m, (assets + material).c_str(), error, sizeof(error)) != DAI_OK || m.triplanar) return 0;
    const char *map = m.base_color_map[0] ? m.base_color_map : m.normal_map;
    gputex::Picture picture;
    if (!map[0] || !daiagent::read_text(assets + map, &bytes) ||
        !gputex::read_picture((const uint8_t *)bytes.data(), bytes.size(), &picture, &ignored) ||
        !picture.w || !picture.h) return 0;
    return (double)std::max(picture.w, picture.h) / std::min(picture.w, picture.h);
}

}  // namespace

void find_stretched_pictures(const World &world, std::vector<Finding> *out) {
    const std::string assets = world.project + "/assets/";
    std::map<std::string, double> shapes;
    for (const Thing &thing : world.things) {
        double edges[3] = { thing.box.x, thing.box.y, thing.box.z };
        std::sort(edges, edges + 3);
        if (edges[2] < LEAST_LENGTH || edges[1] <= 0 || edges[2] / edges[1] <= MOST_STRETCH) continue;
        const std::string material = thing.materials.substr(0, thing.materials.find(';'));
        const auto known = shapes.find(material);
        const double shape = known != shapes.end() ? known->second : shapes[material] = picture_shape(assets, material);
        const double stretch = shape > 0 ? edges[2] / edges[1] / shape : 0;
        if (stretch <= MOST_STRETCH) continue;
        Finding f;
        f.kind = "stretched_picture";
        f.node = thing.name;
        f.place = thing.bounds;
        f.depth = stretch;
        f.score = score::STRETCHED + std::min(99.0, stretch);
        f.toward = daiblock::v3(0, 1, 0);
        char text[96];
        std::snprintf(text, sizeof(text), "' is stretched %.0f times over a face of %.3g x %.3g m", stretch, edges[2], edges[1]);
        f.message = "the picture of '" + material + text + ": give the material `triplanar 1` and `triplanar_scale` in metres";
        out->push_back(std::move(f));
    }
}

}  // namespace daicheck

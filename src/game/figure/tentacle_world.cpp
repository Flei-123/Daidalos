// What a tentacle may not pass through: the colliders of the scene and the terrain.
#include "tentacle_world.hpp"

#include "../game_state.hpp"

#include "dai_query.h"

namespace daigame {
namespace {

const uint32_t MOST_SOLIDS = 256;

}  // namespace

daifigure::Obstacles tentacle_obstacles(dai_node node, const Tentacle &t, const daifigure::Base &base,
                                        const std::vector<dai_node> &through) {
    std::vector<dai_body> ignored;
    bodies_under(node, &ignored);
    for (const auto &other : state().run.tentacles) bodies_under(other.first, &ignored);
    for (dai_node skipped : through) bodies_under(skipped, &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1, 0 };

    float reach = 0.5f;
    for (float l : t.shape.length) reach += l;
    std::vector<dai_solid> found(MOST_SOLIDS);
    found.resize(dai_solids_near(state().world, base.position, reach, &filter, found.data(), MOST_SOLIDS));

    daifigure::Obstacles out;
    for (const dai_solid &s : found) out.solids.push_back({ s.shape, s.half_extent, s.position, s.rotation });
    float unused;
    if (dai_terrain_height(state().world, base.position.x, base.position.z, &unused))
        out.ground = [](dai_vec3 from, float *height) {
            return dai_terrain_height(state().world, from.x, from.z, height) != 0;
        };
    return out;
}

}  // namespace daigame

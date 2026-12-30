#include "pictures.hpp"

#include "game.hpp"

#include "dai_render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daicheck {

using daimodel::add;
using daimodel::length;
using daimodel::mul;
using daimodel::sub;
using daiblock::v3;

namespace {

const double NEAREST_VIEW = 0.9, FARTHEST_VIEW = 4, TOO_CLOSE = 0.3;
const double VIEW_HEIGHTS[] = { 0, 0.8, -0.4 };     // added to the direction's height, tried in this order

// `own_parts`: the named nodes block the view too, up to the finding itself.
bool sees(const World &world, const V3 &eye, const Finding &f, bool own_parts) {
    // Not with the nose on a surface.
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids) {
            Bounds here;
            here.take(eye);
            if (s->bounds().meets(here, TOO_CLOSE) && s->distance(eye, 1) < TOO_CLOSE) return false;
        }
    const V3 to = sub(f.place.centre(), eye);
    const double far = length(to);
    const double short_of_it = std::max(far * 0.5, far - length(f.place.size()) * 0.5 - 0.05);
    for (const Thing &thing : world.things) {
        const bool own = thing.name == f.node || thing.name == f.other;
        if (own && !own_parts) continue;
        for (const auto &s : thing.solids)
            if (s->bvh().occluded(eye, mul(to, 1 / far), own ? short_of_it : far * 0.95)) return false;
    }
    return true;
}

// The rule's side first, then around the finding until the view is free.
V3 eye_for(const World &world, const Finding &f) {
    const V3 size = f.place.size();
    const double away = std::clamp(std::max({ size.x, size.y, size.z }) * 1.6, NEAREST_VIEW, FARTHEST_VIEW);
    const V3 base = daimodel::normalise(add(f.toward, v3(0.25, 0.35, 0.15)));
    for (bool own_parts : { true, false })
        for (double height : VIEW_HEIGHTS)
            for (int turn = 0; turn < 8; ++turn) {
                const double a = turn * 0.785398;
                const V3 dir = daimodel::normalise(v3(base.x * std::cos(a) - base.z * std::sin(a), base.y + height,
                                                      base.x * std::sin(a) + base.z * std::cos(a)));
                const V3 eye = add(f.place.centre(), mul(dir, away));
                if (sees(world, eye, f, own_parts)) return eye;
            }
    return add(f.place.centre(), mul(base, away));
}

dai_vec3 to_vec(const V3 &v) { return { (float)v.x, (float)v.y, (float)v.z }; }

}  // namespace

namespace {

bool take_all(const World &world, std::vector<Finding> *findings, const std::string &folder, int most,
              std::string *error) {
    for (size_t i = 0; i < findings->size() && (int)i < most; ++i) {
        Finding &f = (*findings)[i];
        daigame::Camera camera;
        camera.eye = to_vec(eye_for(world, f));
        camera.look = to_vec(f.place.centre());
        char name[64];
        std::snprintf(name, sizeof(name), "/%02zu_%s.png", i, f.kind.c_str());
        const std::string path = folder + name;
        if (!daigame::render_frame(camera, 1.0f, false, true) ||
            dai_render_write_png(daigame::renderer(), path.c_str()) != DAI_OK) {
            *error = "cannot take " + path;
            return false;
        }
        f.picture = path;
    }
    return true;
}

}  // namespace

bool photograph(const World &world, std::vector<Finding> *findings, const std::string &folder, int most,
                std::string *error) {
    daigame::set_inspection_light(true);
    const bool taken = take_all(world, findings, folder, most, error);
    daigame::set_inspection_light(false);
    return taken;
}

}  // namespace daicheck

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

bool sees(const World &world, const V3 &eye, const Finding &f) {
    // Not with the nose on a surface.
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids) {
            Bounds here;
            here.take(eye);
            if (s->bounds().meets(here, TOO_CLOSE) && s->distance(eye, 1) < TOO_CLOSE) return false;
        }
    const V3 to = sub(f.place.centre(), eye);
    const double far = length(to);
    for (const Thing &thing : world.things) {
        if (thing.name == f.node || thing.name == f.other) continue;
        for (const auto &s : thing.solids)
            if (s->bvh().occluded(eye, mul(to, 1 / far), far * 0.95)) return false;
    }
    return true;
}

// The rule's side first, then around the finding until the view is free.
V3 eye_for(const World &world, const Finding &f) {
    const V3 size = f.place.size();
    const double away = std::clamp(std::max({ size.x, size.y, size.z }) * 1.6, NEAREST_VIEW, FARTHEST_VIEW);
    const V3 base = daimodel::normalise(add(f.toward, v3(0.25, 0.35, 0.15)));
    V3 first = add(f.place.centre(), mul(base, away));
    for (int turn = 0; turn < 8; ++turn) {
        const double a = turn * 0.785398;
        const V3 dir = v3(base.x * std::cos(a) - base.z * std::sin(a), base.y, base.x * std::sin(a) + base.z * std::cos(a));
        const V3 eye = add(f.place.centre(), mul(dir, away));
        if (sees(world, eye, f)) return eye;
    }
    return first;
}

dai_vec3 to_vec(const V3 &v) { return { (float)v.x, (float)v.y, (float)v.z }; }

}  // namespace

bool photograph(const World &world, std::vector<Finding> *findings, const std::string &folder, int most,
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

}  // namespace daicheck

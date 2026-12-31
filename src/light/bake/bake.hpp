// From a scene to its light. Deterministic: the same input gives the same bytes
// on every machine and any number of cores.
#ifndef DAI_LIGHT_BAKE_HPP
#define DAI_LIGHT_BAKE_HPP

#include "../baked_light.hpp"
#include "../photo_sky.hpp"
#include "sampling.hpp"

namespace dailight {

/* A mesh in metres, neither turned nor moved, with one entry per level. */
struct BakeShape {
    std::vector<daimodel::TriMesh> levels;
};

struct BakeObject {
    uint32_t shape = 0;
    bool     mapped = true;     /* gets a light map; otherwise it only blocks and reflects */
    Rgb      albedo, emission;
    LitPart  identity;          /* node, part, transform; the rest is filled in */
    int      group = -1;        /* BakeScene::groups its glow belongs to, -1 = none */
};

struct BakeLamp {
    V3     position, direction;
    Rgb    color;               /* times intensity */
    double range = 1;
    bool   spot = false;
    double cos_inner = 1, cos_outer = 0;
    bool   area = false;        /* a rectangle that shines to its front */
    V3     half_right, half_up; /* from its middle to its edges */
    bool   full = false;        /* its direct light goes into the map too */
    int    group = -1;          /* BakeScene::groups, -1 = none */
};

struct BakeSky {
    Rgb above, below;           /* radiance straight up and straight down */
    SkyDome dome;               /* in place of those two when it has texels */
    Rgb radiance(V3 dir) const {
        if (dome.w) {
            float c[3];
            dome.radiance(dai_vec3{ (float)dir.x, (float)dir.y, (float)dir.z }, c);
            return Rgb{ c[0], c[1], c[2] };
        }
        const float up = (float)dir.y * 0.5f + 0.5f;
        return below * (1 - up) + above * up;
    }
};

struct BakeScene {
    std::vector<BakeShape>  shapes;
    std::vector<BakeObject> objects;
    std::vector<BakeLamp>   lamps;
    V3  to_sun = v3(0, 1, 0);
    Rgb sun;                        /* colour times intensity */
    BakeSky      sky;
    BakeSettings settings;
    std::vector<std::string> groups;    /* lamp groups, each baked on its own */
};

/* An object that was to get a light map and could not: it stays lit live. */
struct BakeSkip {
    uint32_t    object = 0;     /* index into BakeScene::objects */
    std::string reason;
};

struct BakeReport {
    size_t   triangles = 0, texels = 0, probes = 0;
    uint32_t mapped = 0, unmapped = 0;      /* objects */
    uint32_t groups = 0;
    std::vector<BakeSkip> skipped;          /* among the unmapped */
    double   seconds = 0;
};

/* Of everything the result depends on, the baker's own version included. */
uint64_t bake_key(const BakeScene &scene);
bool     bake(const BakeScene &scene, BakedLight *out, BakeReport *report, std::string *error);

} // namespace dailight

#endif

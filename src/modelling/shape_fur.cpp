// Tufts that grow out of the skin of earlier parts, combed one way.
#include "shapes.hpp"

#include "bvh.hpp"
#include "mask.hpp"
#include "noise.hpp"
#include "scatter_element.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kDegree = 0.01745329251994329577;
const double kRooted = 0.12;      /* of its length a tuft starts below the skin */
const double kClear = 5e-4;       /* metres a ray starts above the skin it asks about */
const double kFar = 100;

struct Coat {
    int      count = 1000;
    double   length = 0.03, width = 0.02, lift = 25, jitter = 0.25;
    V3       comb = v3(0, -1, 0), away;
    bool     has_away = false, card = true;
    Mask     mask;
    uint32_t seed = 1;
    std::vector<PictureCell> pictures;
};

struct Root {
    V3 at, normal;
};

bool read_coat(const Json &spec, const Skeleton &skeleton, TextureCache &textures, Coat &c, std::string *err) {
    c.count = std::max(0, integer(spec, "count", c.count));
    c.length = number(spec, "length", c.length);
    c.width = number(spec, "width", c.width);
    c.lift = number(spec, "lift", c.lift);
    c.jitter = number(spec, "jitter", c.jitter);
    c.seed = static_cast<uint32_t>(integer(spec, "seed", 1));
    c.has_away = spec.get("away") != nullptr;
    c.comb = vector3(spec, "comb", c.has_away ? v3(0, 0, 0) : c.comb);
    const std::string element = text(spec, "element", "card");
    if (element != "card" && element != "needle") return fail(err, "fur is made of \"card\" or \"needle\", not \"" + element + "\"");
    c.card = element == "card";
    int joint = -1;
    if (c.has_away && !read_point(spec.get("away"), skeleton, &c.away, &joint, err)) return false;
    return read_mask(spec.get("mask"), skeleton, textures, c.mask, err);
}

std::vector<double> running_area(const TriMesh &m) {
    std::vector<double> sum(m.triangle_count());
    double total = 0;
    for (size_t t = 0; t < sum.size(); ++t) sum[t] = total += length(face_normal(m, t)) / 2;
    return sum;
}

Root root_on(const TriMesh &m, size_t triangle, double a, double b) {
    if (a + b > 1) { a = 1 - a; b = 1 - b; }
    const uint32_t *i = &m.idx[triangle * 3];
    const auto mix = [&](const std::vector<V3> &v) {
        return add(mul(v[i[0]], 1 - a - b), add(mul(v[i[1]], a), mul(v[i[2]], b)));
    };
    return { mix(m.pos), normalise(mix(m.nrm)) };
}

/* Inside another part, or with one right above it: a cap, an eye, a scarf. */
bool covered(const Bvh &everything, const Root &r, double height) {
    Hit h;
    if (!everything.ray(add(r.at, mul(r.normal, kClear)), r.normal, kFar, &h)) return false;
    return h.t < height || dot(face_normal(everything.mesh(), h.triangle), r.normal) > 0;
}

/* The tuft lies across something that is not the skin it grows from. */
bool runs_into_a_part(const Bvh &everything, const Bvh &skin, const Root &r, const Element &e) {
    Hit h, own;
    if (!everything.ray(add(r.at, mul(r.normal, kClear)), e.dir, e.length, &h)) return false;
    return !skin.closest(h.point, kClear, &own);
}

V3 across(V3 v, V3 normal) { return sub(v, mul(normal, dot(v, normal))); }

Element tuft(const Coat &c, const Root &r, int i) {
    const auto rnd = [&](int k) { return hash01(hash3(i, k, 11, c.seed)) * 2 - 1; };
    V3 wish = c.comb;
    if (c.has_away) wish = add(wish, normalise(sub(r.at, c.away)));
    V3 along = across(wish, r.normal);
    /* where the comb points straight into the skin any direction will do */
    if (length(along) < 1e-3) along = across(std::fabs(r.normal.x) < 0.9 ? v3(1, 0, 0) : v3(0, 0, 1), r.normal);
    along = normalise(along);
    along = normalise(add(along, mul(cross(r.normal, along), 1.2 * c.jitter * rnd(1))));
    const double size = 1 + c.jitter * rnd(2), lift = c.lift * (1 + c.jitter * rnd(3)) * kDegree;
    Element e;
    e.length = c.length * size;
    e.width = c.width * size;
    e.shade = hash01(hash3(i, 9, 11, c.seed));
    e.card = c.card;
    e.bulge = c.card ? 0.4 : 0;
    e.picture = c.pictures[hash3(i, 10, 11, c.seed) % c.pictures.size()];
    e.fold = c.card ? 12 * kDegree : 0;
    e.dir = add(mul(along, std::cos(lift)), mul(r.normal, std::sin(lift)));
    e.side = normalise(cross(e.dir, r.normal));       /* a card's front faces away from the skin */
    e.base = sub(r.at, mul(r.normal, e.length * kRooted));
    return e;
}

} // namespace

bool build_fur(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Coat coat;
    TextureCache textures(ctx.folder);
    if (!read_coat(spec, ctx.skeleton, textures, coat, err) || !read_picture_choice(spec, ctx.pictures, coat.pictures, err)) return false;
    if (!ctx.surface || !ctx.ground || ctx.ground->empty()) return fail(err, "fur needs \"on\": the names of earlier parts");
    const TriMesh &skin = *ctx.ground;
    const Bvh skin_tree(skin);
    const std::vector<double> area = running_area(skin);
    for (int i = 0; i < coat.count; ++i) {
        const auto rnd = [&](int k) { return hash01(hash3(i, k, 13, coat.seed)); };
        const double pick = (i + rnd(0)) / coat.count * area.back();
        const size_t triangle = std::min<size_t>(area.size() - 1, std::lower_bound(area.begin(), area.end(), pick) - area.begin());
        const Root root = root_on(skin, triangle, rnd(1), rnd(2));
        if (rnd(3) >= mask_weight(coat.mask, root.at, root.normal)) continue;
        const Element e = tuft(coat, root, i);
        if (covered(*ctx.surface, root, e.length) || runs_into_a_part(*ctx.surface, skin_tree, root, e)) continue;
        emit(out, e, nullptr);
        out.nrm.resize(out.pos.size(), root.normal);  /* lit like the skin below, else every tuft shows */
    }
    return true;
}

} // namespace daimodel

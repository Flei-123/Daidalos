#include "cutout.hpp"

#include "ramp.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kRaysPerSide = 4;     /* per texel, needles are thinner than one */
const double kEnough = 0.4;     /* a texel covered this far is leaf: at one half thin needles are lost */
const double kEdge = 4;         /* steeper than the coverage: texture compression tells leaves from
                                 * glass by how few texels are neither there nor not */
const int kBleed = 12;          /* texels of colour around the leaves, so that filtering finds no rim */

struct Subject {
    TriMesh                       mesh;
    std::vector<const Material *> material;   /* per triangle */
    V3                            lo, hi;
};

struct Texel {
    V3  colour = v3(0, 0, 0), normal = v3(0, 0, 0);
    int hits = 0;
};

bool pose(const Recipe &recipe, const Material &cutout, Subject &out, std::string *err) {
    Recipe picture = recipe;
    picture.parts = cutout.cutout;
    std::vector<Piece> pieces;
    if (!build_pieces(picture, pieces, err)) return false;
    for (const Piece &p : pieces) {
        /* `picture` is gone when the rays are cast: point into the recipe */
        const Material &m = recipe.materials.at(p.material->name);
        if (m.cutout) return fail(err, "material " + cutout.name + ": a cutout cannot be made of cutouts");
        append(out.mesh, with_ramp_uv(p.high, m));
        out.material.insert(out.material.end(), p.high.triangle_count(), &m);
    }
    bounds(out.mesh, &out.lo, &out.hi);
    return true;
}

template <class T> T at_hit(const std::vector<T> &values, const TriMesh &m, const Hit &h, T (*mix)(const T *, const double *)) {
    const uint32_t *i = &m.idx[h.triangle * 3];
    const T corner[3] = { values[i[0]], values[i[1]], values[i[2]] };
    const double weight[3] = { 1 - h.u - h.v, h.u, h.v };
    return mix(corner, weight);
}

V3 mix_vectors(const V3 *c, const double *w) { return add(mul(c[0], w[0]), add(mul(c[1], w[1]), mul(c[2], w[2]))); }

Uv mix_uvs(const Uv *c, const double *w) {
    return Uv{ { float(c[0][0] * w[0] + c[1][0] * w[1] + c[2][0] * w[2]),
                 float(c[0][1] * w[0] + c[1][1] * w[1] + c[2][1] * w[2]) } };
}

void add_ray(const Subject &subject, const Bvh &bvh, V3 from, double depth, Texel &out) {
    Hit h;
    if (!bvh.ray(from, v3(0, -1, 0), depth, &h)) return;
    const Material &m = *subject.material[h.triangle];
    const V3 normal = normalise(at_hit(subject.mesh.nrm, subject.mesh, h, mix_vectors));
    const Uv uv = at_hit(subject.mesh.uv, subject.mesh, h, mix_uvs);
    const V3 colour = m.gradient.empty() ? evaluate(m, h.point, normal, 1e-3).color : ramp_colour(m, uv[0], uv[1]);
    out.colour = add(out.colour, colour);
    out.normal = add(out.normal, normal);
    ++out.hits;
}

uint8_t byte(double x) { return static_cast<uint8_t>(std::max(0.0, std::min(1.0, x)) * 255 + 0.5); }

/* glTF: green points up the picture, against v, which grows with z. */
void store(const Texel &t, size_t at, Maps &out) {
    if (!t.hits) return;
    const V3 c = mul(t.colour, 1.0 / t.hits), n = normalise(t.normal);
    const double covered = double(t.hits) / (kRaysPerSide * kRaysPerSide);
    const double base[4] = { c.x, c.y, c.z, kCutoff + (covered - kEnough) * kEdge };
    const double normal[4] = { n.x * 0.5 + 0.5, -n.z * 0.5 + 0.5, n.y * 0.5 + 0.5, 1 };
    for (int k = 0; k < 4; ++k) {
        out.base[at * 4 + k] = byte(base[k]);
        out.normal[at * 4 + k] = byte(normal[k]);
    }
}

/* Colour and slope only: the holes stay holes. */
void bleed(Maps &maps, std::vector<uint8_t> &covered) {
    dilate(maps, covered, kBleed);
    double sum[3] = { 0, 0, 0 };
    size_t count = 0;
    for (size_t i = 0; i < covered.size(); ++i) {
        if (!covered[i]) continue;
        for (int k = 0; k < 3; ++k) sum[k] += maps.base[i * 4 + k];
        ++count;
    }
    for (size_t i = 0; i < covered.size(); ++i)
        for (int k = 0; k < 3 && !covered[i] && count; ++k) maps.base[i * 4 + k] = static_cast<uint8_t>(sum[k] / count);
}

Texel look_through(const Subject &subject, const Bvh &bvh, int column, int row, int size) {
    const double step = 1.0 / (size * kRaysPerSide);
    Texel out;
    for (int ray = 0; ray < kRaysPerSide * kRaysPerSide; ++ray) {
        const double x = (column * kRaysPerSide + ray % kRaysPerSide + 0.5) * step - 0.5;
        const double z = (row * kRaysPerSide + ray / kRaysPerSide + 0.5) * step;
        add_ray(subject, bvh, v3(x, subject.hi.y + 1, z), subject.hi.y - subject.lo.y + 2, out);
    }
    return out;
}

Maps empty_picture(int size) {
    Maps out;
    out.size = size;
    out.base.assign(size_t(size) * size * 4, 0);
    for (size_t i = 0; i < out.base.size() / 4; ++i) out.normal.insert(out.normal.end(), { 128, 128, 255, 255 });
    return out;
}

} // namespace

bool photograph(const Recipe &recipe, const Material &cutout, Maps &out, std::string *err) {
    Subject subject;
    if (!pose(recipe, cutout, subject, err)) return false;
    const Bvh bvh(subject.mesh);
    const int size = cutout.cutout_size;
    out = empty_picture(size);
    std::vector<uint8_t> covered(size_t(size) * size, 0), alpha(covered.size(), 0);
    size_t seen = 0;
    for (size_t at = 0; at < covered.size(); ++at) {
        const Texel t = look_through(subject, bvh, int(at % size), int(at / size), size);
        store(t, at, out);
        covered[at] = t.hits > 0;
        alpha[at] = out.base[at * 4 + 3];
        seen += covered[at];
    }
    if (!seen) return fail(err, "material " + cutout.name + ": nothing of the cutout lies in x -0.5..0.5, z 0..1");
    bleed(out, covered);
    for (size_t at = 0; at < alpha.size(); ++at) out.base[at * 4 + 3] = alpha[at];
    return true;
}

} // namespace daimodel

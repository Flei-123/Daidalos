#include "cutout.hpp"

#include "ramp.hpp"
#include "scatter_element.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kRaysPerSide = 4;     /* per texel, needles are thinner than one */
const double kEnough = 0.4;     /* a texel covered this far is leaf: at one half thin needles are lost */
const double kEdge = 4;         /* steeper than the coverage: texture compression tells leaves from
                                 * glass by how few texels are neither there nor not */
const int kMostHoles = 64;      /* cards one ray may fall through */
const double kPastSurface = 1e-6;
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

/* Cards inside a picture may only carry pictures that are taken already. */
bool carries_earlier(const TriMesh &cards, int index, int count) {
    for (size_t t = 0; t < cards.idx.size(); t += 3) {
        const Uv &a = cards.uv[cards.idx[t]], &b = cards.uv[cards.idx[t + 1]], &c = cards.uv[cards.idx[t + 2]];
        if (picture_at((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, count) >= index) return false;
    }
    return true;
}

bool pose(const Recipe &recipe, const Material &cutout, int index, Subject &out, std::string *err) {
    Recipe picture = recipe;
    picture.parts = cutout.pictures[index];
    picture.lods.clear();
    std::vector<Piece> pieces;
    if (!build_pieces(picture, pieces, err)) return false;
    for (const Piece &p : pieces) {
        /* `picture` is gone when the rays are cast: point into the recipe */
        const Material &m = recipe.materials.at(p.material->name);
        if (m.cut() && (&m != &cutout || !carries_earlier(p.high, index, static_cast<int>(cutout.pictures.size()))))
            return fail(err, "material " + cutout.name + ": a picture may only show earlier pictures of the same cutout");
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

/* The colour of a card where it is hit; false in one of its holes. */
bool card_colour(const Maps &taken, Uv uv, V3 *colour) {
    const int column = std::min(taken.size - 1, static_cast<int>(uv[0] * taken.size)), row = std::min(taken.size - 1, static_cast<int>(uv[1] * taken.size));
    const uint8_t *texel = &taken.base[(size_t(row) * taken.size + column) * 4];
    *colour = v3(texel[0] / 255.0, texel[1] / 255.0, texel[2] / 255.0);
    return texel[3] >= kCutoff * 255;
}

V3 colour_at(const Material &m, V3 point, V3 normal, Uv uv) {
    return m.gradient.empty() ? evaluate(m, point, normal, 1e-3).color : ramp_colour(m, uv[0], uv[1]);
}

/* Straight down, through the holes of cards, to the first thing there is. */
void add_ray(const Subject &subject, const Bvh &bvh, const Maps &taken, V3 from, double depth, Texel &out) {
    Hit h;
    for (int hits = 0; hits < kMostHoles && bvh.ray(from, v3(0, -1, 0), depth, &h); ++hits) {
        const Material &m = *subject.material[h.triangle];
        const V3 normal = normalise(at_hit(subject.mesh.nrm, subject.mesh, h, mix_vectors));
        const Uv uv = at_hit(subject.mesh.uv, subject.mesh, h, mix_uvs);
        V3 colour;
        const bool there = m.cut() ? card_colour(taken, uv, &colour) : true;
        if (there) {
            out.colour = add(out.colour, m.cut() ? colour : colour_at(m, h.point, normal, uv));
            out.normal = add(out.normal, normal);
            ++out.hits;
            return;
        }
        from = sub(h.point, v3(0, kPastSurface, 0));
    }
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

/* One picture, pixel by pixel, into its cell of the texture. */
size_t take(const Subject &subject, const PictureCell &cell, Maps &out) {
    const Bvh bvh(subject.mesh);
    const int size = static_cast<int>(cell.size * out.size), left = static_cast<int>(cell.u * out.size), low = static_cast<int>(cell.v * out.size);
    const double step = 1.0 / (size * kRaysPerSide), depth = subject.hi.y - subject.lo.y + 2;
    size_t seen = 0;
    for (int at = 0; at < size * size; ++at) {
        Texel texel;
        for (int ray = 0; ray < kRaysPerSide * kRaysPerSide; ++ray) {
            const double x = (at % size * kRaysPerSide + ray % kRaysPerSide + 0.5) * step - 0.5;
            const double z = (at / size * kRaysPerSide + ray / kRaysPerSide + 0.5) * step;
            add_ray(subject, bvh, out, v3(x, subject.hi.y + 1, z), depth, texel);
        }
        store(texel, size_t(low + at / size) * out.size + left + at % size, out);
        seen += texel.hits > 0;
    }
    return seen;
}

Maps empty_picture(int size) {
    Maps out;
    out.size = size;
    out.base.assign(size_t(size) * size * 4, 0);
    for (size_t i = 0; i < out.base.size() / 4; ++i) out.normal.insert(out.normal.end(), { 128, 128, 255, 255 });
    return out;
}

/* Around the leaves of all pictures at once. */
void fill_holes(Maps &out) {
    std::vector<uint8_t> covered(out.base.size() / 4), alpha(covered.size());
    for (size_t at = 0; at < covered.size(); ++at) {
        alpha[at] = out.base[at * 4 + 3];
        covered[at] = alpha[at] > 0;
    }
    bleed(out, covered);
    for (size_t at = 0; at < alpha.size(); ++at) out.base[at * 4 + 3] = alpha[at];
}

} // namespace

bool photograph(const Recipe &recipe, const Material &cutout, Maps &out, std::string *err) {
    out = empty_picture(cutout.cutout_size);
    const int count = static_cast<int>(cutout.pictures.size());
    for (int i = 0; i < count; ++i) {
        Subject subject;
        if (!pose(recipe, cutout, i, subject, err)) return false;
        if (!take(subject, picture_cell(i, count), out))
            return fail(err, "material " + cutout.name + ": nothing of picture " + std::to_string(i) + " lies in x -0.5..0.5, z 0..1");
    }
    fill_holes(out);
    return true;
}

} // namespace daimodel

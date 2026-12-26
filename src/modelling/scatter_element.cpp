#include "scatter_element.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;

int pictures_per_row(int count) { return static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))); }

/* Where a leaf's spine is at a fraction of its length, and which way it goes. */
struct Spine { V3 at, dir, other; };

Spine spine_at(const Element &e, double t) {
    const V3 other = normalise(cross(e.dir, e.side));
    if (e.bend == 0) return { add(e.base, mul(e.dir, e.length * t)), e.dir, other };
    const double a = e.bend * t, r = e.length / e.bend;      /* an arc, falling towards `other` */
    return { add(e.base, add(mul(e.dir, r * std::sin(a)), mul(other, r * (1 - std::cos(a))))),
             add(mul(e.dir, std::cos(a)), mul(other, std::sin(a))),
             sub(mul(other, std::cos(a)), mul(e.dir, std::sin(a))) };
}

/* Width of a leaf at t: full at the bulge, nothing at both ends. */
double breadth(double t, double bulge) {
    const double d = t < bulge ? (bulge - t) / bulge : (t - bulge) / (1 - bulge);
    return std::sqrt(std::max(0.0, 1 - d * d * (0.35 + 0.65 * d)));
}

/* Four corners: base, tip and one on either side, which hang a little lower, so
 * that the kite has an upper and a lower side and is a closed body. */
void emit_card(TriMesh &m, const Element &e, const Weights *w) {
    const uint32_t first = static_cast<uint32_t>(m.pos.size());
    const V3 down = normalise(cross(e.dir, e.side)), middle = add(e.base, mul(e.dir, e.length * e.bulge));
    const double half = 0.5 * e.width;
    auto put = [&](V3 p, double u, double v) {
        m.pos.push_back(p);
        const PictureCell &c = e.picture;
        m.uv.push_back(Uv{ { static_cast<float>(c.u + u * c.size), static_cast<float>(c.v + v * c.size) } });
        if (w) m.skin.push_back(*w);
    };
    auto wing = [&](double way) {
        return add(middle, add(mul(e.side, way * half * std::cos(e.fold)), mul(down, half * std::sin(e.fold))));
    };
    put(e.base, 0.5, 0);
    put(add(e.base, mul(e.dir, e.length)), 0.5, 1);
    put(wing(1), 0, e.bulge);           /* `side` is on the right when looking along `dir`, x of the picture on the left */
    put(wing(-1), 1, e.bulge);
    for (uint32_t corner : { 0, 1, 3, 0, 2, 1, 0, 3, 2, 1, 2, 3 }) m.idx.push_back(first + corner);
}

/* Rings from base to tip. Always closed. */
void emit_solid(TriMesh &m, const Element &e, const Weights *w) {
    const uint32_t first = static_cast<uint32_t>(m.pos.size()), sides = static_cast<uint32_t>(e.sides);
    const float u = static_cast<float>(e.shade);
    auto put = [&](V3 p, double v) {
        m.pos.push_back(p);
        m.uv.push_back(Uv{ { u, static_cast<float>(v) } });
        if (w) m.skin.push_back(*w);
    };
    const bool bulged = e.bulge > 0;
    for (int row = 0; row < e.rows; ++row) {
        const double t = e.rows > 1 ? (row + 0.6) / (e.rows + 0.2) : bulged ? e.bulge : 0;
        const double half = 0.5 * e.width * (e.rows > 1 ? breadth(t, e.bulge) : 1);
        const Spine s = spine_at(e, t);
        for (int i = 0; i < e.sides; ++i) {
            const double a = kTau * i / e.sides, out = half * std::cos(a);
            const double across = 0.5 * e.width * e.flatten * std::sin(a) - std::fabs(out) * std::sin(e.fold);
            put(add(s.at, add(mul(e.side, out * std::cos(e.fold)), mul(s.other, across))), t);
        }
    }
    const uint32_t last = first + (e.rows - 1) * sides, tip = last + sides, root = tip + 1;
    put(spine_at(e, 1).at, 1.0);
    if (bulged) put(e.base, 0.0);
    for (uint32_t i = 0; i < sides; ++i) {
        const uint32_t j = (i + 1) % sides;
        for (uint32_t ring = first; ring < last; ring += sides)
            m.idx.insert(m.idx.end(), { ring + i, ring + j, ring + sides + j, ring + i, ring + sides + j, ring + sides + i });
        m.idx.insert(m.idx.end(), { last + i, last + j, tip });
        if (bulged) m.idx.insert(m.idx.end(), { first + j, first + i, root });
    }
    if (!bulged)
        for (uint32_t i = 1; i + 1 < sides; ++i)
            m.idx.insert(m.idx.end(), { first, first + i + 1, first + i });
}

} // namespace

PictureCell picture_cell(int index, int count) {
    const int row = pictures_per_row(count);
    return { double(index % row) / row, double(index / row) / row, 1.0 / row };
}

int picture_at(double u, double v, int count) {
    const int row = pictures_per_row(count);
    return static_cast<int>(v * row) * row + static_cast<int>(u * row);
}

bool read_picture_choice(const Json &spec, int count, std::vector<PictureCell> &out, std::string *err) {
    const Json *wish = spec.get("picture");
    const size_t choices = wish && wish->type == Json::ARRAY ? wish->size() : 1;
    for (size_t i = 0; i < choices; ++i) {
        const int index = !wish ? 0 : static_cast<int>((wish->type == Json::ARRAY ? *wish->at(i) : *wish).num());
        if (index < 0 || index >= count) return fail(err, "\"picture\" " + std::to_string(index) + ": the cutout has " + std::to_string(count));
        out.push_back(picture_cell(index, count));
    }
    return !out.empty() || fail(err, "\"picture\" names none");
}

void emit(TriMesh &m, const Element &e, const Weights *w) { (e.card ? emit_card : emit_solid)(m, e, w); }

} // namespace daimodel

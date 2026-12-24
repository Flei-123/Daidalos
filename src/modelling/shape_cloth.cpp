// Things sewn from cloth: "cushion", a stuffed cover, and "drape", a sheet that
// hangs in folds or falls over the parts built before.
#include "bvh.hpp"
#include "cloth.hpp"
#include "noise.hpp"
#include "shapes.hpp"
#include "sweep.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
const double kBend = 0.15, kGive = 0.35;     /* how much cloth resists folding, and being pushed together */
const double kUneven = 0.15;                 /* of a cell: a perfect sheet would never decide where to fold */
const int    kMostCells = 160;
/* Metres: the body below loses triangles later, its corners must not poke through. */
const double kClearance = 0.010;

int cells_along(double size, double cell) {
    return std::max(1, std::min(kMostCells, static_cast<int>(std::lround(size / cell))));
}

void add_quad(Cloth &c, uint32_t a, uint32_t b, uint32_t d, uint32_t e, bool flip) {
    if (flip) c.idx.insert(c.idx.end(), { a, b, e, b, d, e });
    else c.idx.insert(c.idx.end(), { a, b, d, a, d, e });
}

void roughen(Cloth &c, double by, uint32_t seed) {
    for (size_t i = 0; i < c.pos.size(); ++i) {
        const int n = static_cast<int>(i);
        auto rnd = [&](int k) { return (hash01(hash3(n, k, 5, seed)) - 0.5) * by; };
        if (!c.pinned[i]) c.pos[i] = add(c.pos[i], v3(rnd(1), rnd(2), rnd(3)));
    }
}

/* ---- cushion: the six sides of a box, sewn together at its edges ---------- */

struct Cover {
    int    n[3];
    double size[3];        /* as cut */
    double fullness, seam;
    int    thin;           /* the axis between the two large sides */
    double taper;          /* corners cut back: a square cover inflates to a star */
    Cloth  cloth;
    std::map<std::array<int, 3>, uint32_t> known;

    uint32_t point(std::array<int, 3> at) {
        const auto found = known.find(at);
        if (found != known.end()) return found->second;
        V3 p;
        double *axis[3] = { &p.x, &p.y, &p.z };
        for (int k = 0; k < 3; ++k) *axis[k] = double(at[k]) / n[k] - 0.5;
        double &u = *axis[(thin + 1) % 3], &v = *axis[(thin + 2) % 3];
        const double keep_u = 1 - 4 * taper * v * v, keep_v = 1 - 4 * taper * u * u;
        u *= keep_u;
        v *= keep_v;
        for (int k = 0; k < 3; ++k) *axis[k] *= size[k];
        cloth.pos.push_back(p);
        cloth.pinned.push_back(0);
        return known[at] = static_cast<uint32_t>(cloth.pos.size() - 1);
    }

    bool on_seam(const std::array<int, 3> &a, const std::array<int, 3> &b) const {
        int edges = 0;
        for (int k = 0; k < 3; ++k) edges += a[k] == b[k] && (a[k] == 0 || a[k] == n[k]);
        return edges >= 2;
    }

    void thread(std::array<int, 3> a, std::array<int, 3> b, bool bending) {
        const uint32_t i = point(a), j = point(b);
        const double cut = length(sub(cloth.pos[i], cloth.pos[j]));
        if (bending) cloth.threads.push_back({ i, j, cut * fullness, 0, kBend });
        else if (on_seam(a, b)) cloth.threads.push_back({ i, j, cut * seam, 1, 1 });
        else cloth.threads.push_back({ i, j, cut * fullness, 1, kGive });
    }
};

/* One side, spanned by axes u and v at the low or high end of axis w. */
void sew_side(Cover &cover, int w, bool high) {
    const int u = (w + 1) % 3, v = (w + 2) % 3;
    auto at = [&](int i, int k) {
        std::array<int, 3> p{};
        p[u] = i; p[v] = k; p[w] = high ? cover.n[w] : 0;
        return p;
    };
    for (int i = 0; i <= cover.n[u]; ++i)
        for (int k = 0; k <= cover.n[v]; ++k) {
            const bool right = i < cover.n[u], up = k < cover.n[v];
            if (right) cover.thread(at(i, k), at(i + 1, k), false);
            if (up) cover.thread(at(i, k), at(i, k + 1), false);
            if (i + 2 <= cover.n[u]) cover.thread(at(i, k), at(i + 2, k), true);
            if (k + 2 <= cover.n[v]) cover.thread(at(i, k), at(i, k + 2), true);
            if (!right || !up) continue;
            cover.thread(at(i, k), at(i + 1, k + 1), false);
            cover.thread(at(i + 1, k), at(i, k + 1), false);
            const uint32_t a = cover.point(at(i, k)), b = cover.point(at(i + 1, k));
            const uint32_t c = cover.point(at(i + 1, k + 1)), d = cover.point(at(i, k + 1));
            const bool flip = (i + k) & 1;
            if (high) add_quad(cover.cloth, a, b, c, d, flip);
            else add_quad(cover.cloth, d, c, b, a, flip);
        }
}

/* The outline of the side at height `level` of axis w, once around. */
std::vector<V3> outline(Cover &cover, int w, int level) {
    const int u = (w + 1) % 3, v = (w + 2) % 3;
    std::vector<V3> loop;
    auto put = [&](int i, int k) {
        std::array<int, 3> p{};
        p[u] = i; p[v] = k; p[w] = level;
        loop.push_back(cover.cloth.pos[cover.point(p)]);
    };
    for (int i = 0; i < cover.n[u]; ++i) put(i, 0);
    for (int k = 0; k < cover.n[v]; ++k) put(cover.n[u], k);
    for (int i = cover.n[u]; i > 0; --i) put(i, cover.n[v]);
    for (int k = cover.n[v]; k > 0; --k) put(0, k);
    return loop;
}

int thinnest(V3 size) {
    if (size.x <= size.y && size.x <= size.z) return 0;
    return size.y <= size.z ? 1 : 2;
}

void add_piping(Cover &cover, int w, double radius, TriMesh &out) {
    std::vector<V3> low = outline(cover, w, 0);
    const std::vector<V3> high = outline(cover, w, cover.n[w]);
    if (cover.n[w] == 1) {                     /* two sides meet in one seam */
        for (size_t i = 0; i < low.size(); ++i) low[i] = lerp(low[i], high[i], 0.5);
        append(out, tube(low, true, radius, 6));
        return;
    }
    append(out, tube(low, true, radius, 6));
    append(out, tube(high, true, radius, 6));
}

TriMesh mesh_of(const Cloth &c) {
    TriMesh m;
    m.pos = c.pos;
    m.idx = c.idx;
    return m;
}

/* ---- drape: one sheet ----------------------------------------------------- */

struct Sheet {
    int   across, down;
    Cloth cloth;

    uint32_t point(int i, int k) const { return static_cast<uint32_t>(k * (across + 1) + i); }
};

/* `rest` tells the threads how long they are: flat cloth, or the folds as laid. */
void weave(Sheet &s, double stretch) {
    Cloth &c = s.cloth;
    auto thread = [&](uint32_t a, uint32_t b, bool bending) {
        const double rest = length(sub(c.pos[a], c.pos[b])) * stretch;
        c.threads.push_back({ a, b, rest, bending ? 0.0 : 1.0, bending ? kBend : kGive });
    };
    for (int k = 0; k <= s.down; ++k)
        for (int i = 0; i <= s.across; ++i) {
            const uint32_t at = s.point(i, k);
            if (i < s.across) thread(at, s.point(i + 1, k), false);
            if (k < s.down) thread(at, s.point(i, k + 1), false);
            if (i + 2 <= s.across) thread(at, s.point(i + 2, k), true);
            if (k + 2 <= s.down) thread(at, s.point(i, k + 2), true);
            if (i == s.across || k == s.down) continue;
            thread(at, s.point(i + 1, k + 1), false);
            thread(s.point(i + 1, k), s.point(i, k + 1), false);
            add_quad(c, at, s.point(i, k + 1), s.point(i + 1, k + 1), s.point(i + 1, k), (i + k) & 1);
        }
}

/* Hangs from y = 0 in pleats that are never quite alike and open downwards. */
void hang(Sheet &s, double wide, double high, const Json &spec, uint32_t seed) {
    const Json *folds = spec.get("folds");
    const double count = folds ? number(*folds, "count", 8) : 8, depth = folds ? number(*folds, "depth", 0.05) : 0.05;
    const double jitter = folds ? number(*folds, "jitter", 0.35) : 0.35;
    for (int k = 0; k <= s.down; ++k)
        for (int i = 0; i <= s.across; ++i) {
            const double u = double(i) / s.across, v = double(k) / s.down;
            const double drift = jitter * fbm(v3(u * count * 0.45, v * 1.2, 3.7), 2, seed);
            const double size = 1 + 1.4 * jitter * fbm(v3(u * count * 0.6, v * 0.8, 9.1), 2, seed + 1);
            const double wave = std::sin(kTau * (u * count + drift));
            s.cloth.pos.push_back(v3((u - 0.5) * wide, -v * high, 0.5 * depth * size * (0.75 + 0.35 * v) * wave));
            s.cloth.pinned.push_back(k == 0);
        }
}

void lay_flat(Sheet &s, double wide, double high, V3 centre, double turn) {
    for (int k = 0; k <= s.down; ++k)
        for (int i = 0; i <= s.across; ++i) {
            const V3 flat = v3((double(i) / s.across - 0.5) * wide, 0, (double(k) / s.down - 0.5) * high);
            s.cloth.pos.push_back(add(centre, rotate_euler(flat, v3(0, turn, 0))));
            s.cloth.pinned.push_back(0);
        }
}

/* Two layers and a hem, so that the sheet is a body like any other part. */
TriMesh thicken(const Sheet &s, double thickness) {
    TriMesh m = mesh_of(s.cloth);
    compute_normals(m, 180);                    /* smooth: one normal per point */
    const uint32_t n = static_cast<uint32_t>(s.cloth.pos.size());
    TriMesh out;
    for (double side : { 0.5, -0.5 })
        for (uint32_t i = 0; i < n; ++i) out.pos.push_back(add(m.pos[i], mul(m.nrm[i], side * thickness)));
    out.idx = m.idx;
    for (size_t i = 0; i < m.idx.size(); i += 3)
        out.idx.insert(out.idx.end(), { n + m.idx[i], n + m.idx[i + 2], n + m.idx[i + 1] });
    auto hem = [&](uint32_t a, uint32_t b) { out.idx.insert(out.idx.end(), { b, a, n + a, b, n + a, n + b }); };
    for (int i = 0; i < s.across; ++i) {
        hem(s.point(i + 1, 0), s.point(i, 0));
        hem(s.point(i, s.down), s.point(i + 1, s.down));
    }
    for (int k = 0; k < s.down; ++k) {
        hem(s.point(0, k), s.point(0, k + 1));
        hem(s.point(s.across, k + 1), s.point(s.across, k));
    }
    return out;
}

} // namespace

bool build_cushion(const Json &spec, const ShapeContext &, TriMesh &out, std::string *err) {
    const V3 size = vector3(spec, "size", v3(0.45, 0.45, 0.14));
    const double cell = number(spec, "cell", 0.015);
    if (size.x <= 0 || size.y <= 0 || size.z <= 0 || cell <= 0)
        return fail(err, "a cushion needs a \"size\" [x, y, z] and a \"cell\" above 0");
    Cover cover;
    cover.fullness = number(spec, "fullness", 1.04);
    cover.seam = number(spec, "seam", 0.97);
    cover.taper = number(spec, "taper", 0.06);
    const int thin = cover.thin = thinnest(size);
    const double sides[3] = { size.x, size.y, size.z };
    for (int k = 0; k < 3; ++k) cover.size[k] = k == thin ? number(spec, "rim", sides[k]) : sides[k];
    for (int k = 0; k < 3; ++k) cover.n[k] = cells_along(cover.size[k], cell);
    for (int axis = 0; axis < 3; ++axis)
        for (bool high : { false, true }) sew_side(cover, axis, high);
    roughen(cover.cloth, kUneven * cell, static_cast<uint32_t>(integer(spec, "seed", 1)));
    Settling how;
    how.steps = std::max(1, std::min(2000, integer(spec, "steps", 240)));
    how.gravity = 0;                            /* the filling carries itself */
    how.volume = number(spec, "fill", 1) * size.x * size.y * size.z;
    settle(cover.cloth, how);
    out = mesh_of(cover.cloth);
    const double piping = number(spec, "piping", 0);
    if (piping > 0) add_piping(cover, thin, piping, out);
    return true;
}

bool build_drape(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const Json *size = spec.get("size");
    if (!size || size->size() != 2) return fail(err, "a drape has a \"size\" [width, length]");
    const double wide = size->at(0)->num(), high = size->at(1)->num(), cell = number(spec, "cell", 0.03);
    if (wide <= 0 || high <= 0 || cell <= 0) return fail(err, "a drape's \"size\" and \"cell\" are above 0");
    const bool hangs = spec.get("folds") != nullptr, falls = flag(spec, "on_surface", false);
    if (hangs == falls) return fail(err, "a drape either hangs in \"folds\" or falls \"on_surface\"");
    if (falls && !ctx.surface) return fail(err, "\"on_surface\" needs a part before this one");
    Sheet sheet;
    sheet.across = cells_along(wide, number(spec, "cell_across", cell));
    sheet.down = cells_along(high, cell);
    const uint32_t seed = static_cast<uint32_t>(integer(spec, "seed", 1));
    if (hangs) hang(sheet, wide, high, spec, seed);
    else lay_flat(sheet, wide, high, vector3(spec, "from", v3(0, 1, 0)), number(spec, "turn", 0));
    weave(sheet, number(spec, "fullness", 1));
    roughen(sheet.cloth, kUneven * cell, seed);
    Settling how;
    how.steps = std::max(1, std::min(2000, integer(spec, "steps", 240)));
    how.body = falls ? ctx.surface : nullptr;
    how.has_floor = spec.get("floor") != nullptr;
    how.floor = number(spec, "floor", 0);
    const double thickness = number(spec, "thickness", 0.004);
    how.gap = thickness * 0.5 + kClearance;
    settle(sheet.cloth, how);
    out = thicken(sheet, thickness);
    return true;
}

} // namespace daimodel

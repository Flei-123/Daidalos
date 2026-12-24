// Marching tetrahedra: six tets per cube around one diagonal. More triangles
// than marching cubes, but no ambiguous case and therefore no holes; the
// relaxation pass and the simplifier take care of the triangle quality.
#include "sdf.hpp"

#include "dai_parallel.hpp"

#include <cmath>
#include <unordered_map>

namespace daimodel {

namespace {

const int kTets[6][4] = { { 0, 1, 3, 7 }, { 0, 3, 2, 7 }, { 0, 2, 6, 7 },
                          { 0, 6, 4, 7 }, { 0, 4, 5, 7 }, { 0, 5, 1, 7 } };
const int kBlock = 6;          /* grid points per skip block and axis */
const int kVertexBlock = 512;  /* vertices handed to a core at a time */
const int kMaxAxis = 640;      /* bounds memory: 640^3 floats is already 1 GB */

struct Grid {
    V3 origin;
    double cell = 0;
    int n[3] = { 0, 0, 0 };
    std::vector<float> value;

    size_t at(int x, int y, int z) const {
        return (static_cast<size_t>(z) * n[1] + y) * n[0] + x;
    }
    V3 point(int x, int y, int z) const {
        return add(origin, v3(x * cell, y * cell, z * cell));
    }
};

/* Blocks far from the surface get one evaluation. The factor covers the fields
 * that are not exact distances (ellipsoids, blends). */
void sample_block(const Field &f, Grid &g, int bx, int by, int bz) {
    const int end[3] = { std::min(bx + kBlock, g.n[0]), std::min(by + kBlock, g.n[1]),
                         std::min(bz + kBlock, g.n[2]) };
    const double half = kBlock * 0.5 * g.cell;
    const double centre = f.eval(add(g.point(bx, by, bz), v3(half, half, half)));
    const bool far = std::fabs(centre) > half * 1.7320508 * 2.0 + g.cell + 2 * f.offset_reach;
    for (int z = bz; z < end[2]; ++z)
        for (int y = by; y < end[1]; ++y)
            for (int x = bx; x < end[0]; ++x) {
                double v = far ? centre : f.eval(g.point(x, y, z));
                /* an exact zero would put a vertex on a grid point and pinch
                 * the surface into a non manifold knot */
                if (std::fabs(v) < 1e-9) v = 1e-9;
                g.value[g.at(x, y, z)] = static_cast<float>(v);
            }
}

struct Mesher {
    const Grid &g;
    TriMesh &out;
    std::unordered_map<uint64_t, uint32_t> edges;

    V3 position_of(size_t index) const {
        const int x = static_cast<int>(index % g.n[0]);
        const int y = static_cast<int>((index / g.n[0]) % g.n[1]);
        const int z = static_cast<int>(index / (static_cast<size_t>(g.n[0]) * g.n[1]));
        return g.point(x, y, z);
    }

    uint32_t vertex(size_t a, size_t b) {
        if (a > b) std::swap(a, b);
        const uint64_t key = (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
        auto found = edges.find(key);
        if (found != edges.end()) return found->second;
        const double va = g.value[a], vb = g.value[b];
        double t = va / (va - vb);
        t = t < 0.03 ? 0.03 : (t > 0.97 ? 0.97 : t);
        const uint32_t id = static_cast<uint32_t>(out.pos.size());
        out.pos.push_back(lerp(position_of(a), position_of(b), t));
        edges.emplace(key, id);
        return id;
    }

    void triangle(uint32_t a, uint32_t b, uint32_t c, V3 outward) {
        const V3 n = cross(sub(out.pos[b], out.pos[a]), sub(out.pos[c], out.pos[a]));
        if (dot(n, outward) < 0) std::swap(b, c);
        out.idx.insert(out.idx.end(), { a, b, c });
    }

    void tet(const size_t id[4]) {
        size_t in[4], outside[4];
        int ni = 0, no = 0;
        for (int k = 0; k < 4; ++k)
            if (g.value[id[k]] < 0) in[ni++] = id[k];
            else outside[no++] = id[k];
        if (!ni || !no) return;
        V3 ci = v3(0, 0, 0), co = v3(0, 0, 0);
        for (int k = 0; k < ni; ++k) ci = add(ci, mul(position_of(in[k]), 1.0 / ni));
        for (int k = 0; k < no; ++k) co = add(co, mul(position_of(outside[k]), 1.0 / no));
        const V3 dir = sub(co, ci);
        if (ni == 1) {
            triangle(vertex(in[0], outside[0]), vertex(in[0], outside[1]), vertex(in[0], outside[2]), dir);
        } else if (ni == 3) {
            triangle(vertex(in[0], outside[0]), vertex(in[1], outside[0]), vertex(in[2], outside[0]), dir);
        } else {
            const uint32_t a = vertex(in[0], outside[0]), b = vertex(in[0], outside[1]);
            const uint32_t c = vertex(in[1], outside[1]), d = vertex(in[1], outside[0]);
            triangle(a, b, c, dir);
            triangle(a, c, d, dir);
        }
    }

    void cube(int x, int y, int z) {
        size_t corner[8];
        bool negative = false, positive = false;
        for (int k = 0; k < 8; ++k) {
            corner[k] = g.at(x + (k & 1), y + ((k >> 1) & 1), z + ((k >> 2) & 1));
            (g.value[corner[k]] < 0 ? negative : positive) = true;
        }
        if (!negative || !positive) return;
        for (const auto &t : kTets) {
            const size_t id[4] = { corner[t[0]], corner[t[1]], corner[t[2]], corner[t[3]] };
            tet(id);
        }
    }
};

/* Moves every vertex towards its neighbours' centre and back onto the surface:
 * removes the grid's staircase pattern without shrinking the shape. */
void relax(const Field &f, TriMesh &m, double cell, int rounds) {
    for (int r = 0; r < rounds; ++r) {
        std::vector<V3> sum(m.pos.size(), v3(0, 0, 0));
        std::vector<int> count(m.pos.size(), 0);
        for (size_t t = 0; t < m.idx.size(); t += 3)
            for (int k = 0; k < 3; ++k) {
                const uint32_t a = m.idx[t + k], b = m.idx[t + (k + 1) % 3];
                sum[a] = add(sum[a], m.pos[b]); ++count[a];
                sum[b] = add(sum[b], m.pos[a]); ++count[b];
            }
        daipar::for_rows((int)m.pos.size(), [&](int i) {
            if (!count[i]) return;
            V3 p = lerp(m.pos[i], mul(sum[i], 1.0 / count[i]), 0.6);
            const double d = f.eval(p);
            if (std::fabs(d) < cell) p = sub(p, mul(f.gradient(p), d));
            m.pos[i] = p;
        }, kVertexBlock);
    }
}

} // namespace

TriMesh polygonise(const Field &field, double cell) {
    TriMesh out;
    if (field.nodes.empty() || cell <= 0) return out;
    V3 lo, hi;
    field.bounds(&lo, &hi);
    Grid g;
    const double extent = std::fmax(hi.x - lo.x, std::fmax(hi.y - lo.y, hi.z - lo.z));
    g.cell = std::fmax(cell, extent / (kMaxAxis - 8));
    /* two empty cells of margin: the surface never touches the grid border,
     * which is what keeps it closed */
    g.origin = sub(lo, v3(g.cell * 2.37, g.cell * 2.41, g.cell * 2.43));
    g.n[0] = static_cast<int>(std::ceil((hi.x - lo.x) / g.cell)) + 6;
    g.n[1] = static_cast<int>(std::ceil((hi.y - lo.y) / g.cell)) + 6;
    g.n[2] = static_cast<int>(std::ceil((hi.z - lo.z) / g.cell)) + 6;
    g.value.assign(static_cast<size_t>(g.n[0]) * g.n[1] * g.n[2], 1.0f);
    daipar::for_rows((g.n[2] + kBlock - 1) / kBlock, [&](int layer) {
        for (int y = 0; y < g.n[1]; y += kBlock)
            for (int x = 0; x < g.n[0]; x += kBlock) sample_block(field, g, x, y, layer * kBlock);
    }, 1);

    Mesher mesher{ g, out, {} };
    for (int z = 0; z + 1 < g.n[2]; ++z)
        for (int y = 0; y + 1 < g.n[1]; ++y)
            for (int x = 0; x + 1 < g.n[0]; ++x) mesher.cube(x, y, z);

    relax(field, out, g.cell, 3);
    out.nrm.resize(out.pos.size());
    daipar::for_rows((int)out.pos.size(), [&](int i) { out.nrm[i] = field.gradient(out.pos[i]); }, kVertexBlock);
    return out;
}

} // namespace daimodel

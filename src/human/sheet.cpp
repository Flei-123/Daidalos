#include "sheet.hpp"

#include "../dai_parallel.hpp"
#include "../modelling/morphs.hpp"
#include "../modelling/simplify.hpp"

#include <algorithm>
#include <map>

namespace daihuman {

using namespace daimodel;

namespace {

const double NOTHING = 2e-5;           /* metres a face shape has to move a point to count */
const char *const FACE = "face/";

/* A point with several places in the picture becomes several vertices. */
struct Corners {
    std::vector<uint32_t> point;           /* per vertex */
    std::map<std::pair<uint16_t, uint16_t>, uint32_t> known;

    uint32_t vertex(uint16_t p, uint16_t uv) {
        const auto added = known.insert({ { p, uv }, uint32_t(point.size()) });
        if (added.second) point.push_back(p);
        return added.first->second;
    }
};

void triangles(const Sheet &sheet, Corners &corners, TriMesh *out) {
    for (const Quad &q : sheet.quads) {
        uint32_t v[4];
        for (size_t k = 0; k < 4; ++k) v[k] = corners.vertex(q.v[k], q.uv[k]);
        out->idx.insert(out->idx.end(), { v[0], v[1], v[2] });
        if (q.v[2] != q.v[3]) out->idx.insert(out->idx.end(), { v[0], v[2], v[3] });
    }
}

void thin_out(size_t budget, TriMesh *m) {
    if (!budget || m->triangle_count() <= budget) return;
    TriMesh thin = simplify(*m, budget);
    carry_morphs(*m, thin);
    *m = std::move(thin);
}

class FaceShapes {
public:
    FaceShapes(const Body &body, const Sheet &sheet, const std::vector<V3> &posed, const std::vector<V3> &normals, const std::vector<Motion> &motions)
        : body_(body), sheet_(sheet), posed_(posed), normals_(normals), motions_(motions) {
        for (const Shape &s : body.pack->shapes) if (s.name.compare(0, 5, FACE) == 0) shapes_.push_back(&s);
    }

    /* Every shape is named, also one that leaves this sheet alone: all surfaces of
     * a model count their shapes alike. */
    std::vector<Morph> on(const std::vector<uint32_t> &point_of_vertex) const {
        std::vector<Morph> out(shapes_.size());
        daipar::for_rows(int(shapes_.size()), [&](int i) { out[size_t(i)] = one(*shapes_[size_t(i)], point_of_vertex); }, 1);
        return std::any_of(out.begin(), out.end(), [](const Morph &m) { return !m.at.empty(); }) ? out : std::vector<Morph>();
    }

private:
    Morph one(const Shape &shape, const std::vector<uint32_t> &point_of_vertex) const {
        std::vector<V3> body_moves(body_.points.size(), v3(0, 0, 0));
        /* shapes were made on the average face; a larger head opens its mouth wider */
        const double scale = body_.head_scale;
        for (size_t i = 0; i < shape.vertex.size(); ++i) body_moves[shape.vertex[i]] = mul(shape.at(i), scale);
        std::vector<V3> moved = posed_;
        std::vector<bool> moves(posed_.size(), false);
        bool any = false;
        for (size_t p = 0; p < posed_.size(); ++p) {
            V3 d = v3(0, 0, 0);
            for (size_t k = 0; k < 3; ++k) d = add(d, mul(body_moves[sheet_.anchors[p].point[k]], sheet_.anchors[p].share[k]));
            if (length(d) < NOTHING) continue;
            moved[p] = add(posed_[p], turn(motions_[p].q, d));
            moves[p] = any = true;
        }
        Morph out;
        out.name = shape.name.substr(5);
        if (!any) return out;
        const std::vector<V3> normals = normals_of(moved, sheet_.quads);
        for (uint32_t v = 0; v < point_of_vertex.size(); ++v) {
            const uint32_t p = point_of_vertex[v];
            const V3 turned = sub(normals[p], normals_[p]);
            if (!moves[p] && length(turned) < 0.01) continue;
            out.at.push_back(v);
            out.move.push_back(sub(moved[p], posed_[p]));
            out.turn.push_back(turned);
        }
        return out;
    }

    const Body &body_;
    const Sheet &sheet_;
    const std::vector<V3> &posed_, &normals_;
    const std::vector<Motion> &motions_;
    std::vector<const Shape *> shapes_;
};

} // namespace

std::vector<std::pair<uint16_t, uint16_t>> open_edges(const std::vector<Quad> &quads) {
    std::map<std::pair<uint16_t, uint16_t>, int> uses;
    for (const Quad &q : quads)
        for (size_t k = 0; k < 4; ++k) {
            const uint16_t a = q.v[k], b = q.v[(k + 1) % 4];
            if (a != b) ++uses[{ std::min(a, b), std::max(a, b) }];
        }
    std::vector<std::pair<uint16_t, uint16_t>> out;
    for (const auto &edge : uses)
        if (edge.second == 1) out.push_back(edge.first);
    return out;
}

std::vector<V3> open_ends(const std::vector<V3> &points, const std::vector<Quad> &quads) {
    std::vector<V3> out;
    for (const auto &edge : open_edges(quads)) {
        const V3 &a = points[edge.first], &b = points[edge.second];
        out.insert(out.end(), { a, lerp(a, b, 0.5), b });
    }
    return out;
}

std::vector<V3> normals_of(const std::vector<V3> &points, const std::vector<Quad> &quads) {
    std::vector<V3> out(points.size(), v3(0, 0, 0));
    for (const Quad &q : quads) {
        const V3 n = cross(sub(points[q.v[2]], points[q.v[0]]), sub(points[q.v[3]], points[q.v[1]]));
        const V3 face = q.v[2] == q.v[3] ? cross(sub(points[q.v[1]], points[q.v[0]]), sub(points[q.v[2]], points[q.v[0]])) : n;
        for (size_t k = 0; k < (q.v[2] == q.v[3] ? 3u : 4u); ++k) out[q.v[k]] = add(out[q.v[k]], face);
    }
    for (V3 &n : out) n = length(n) > 0 ? normalise(n) : v3(0, 1, 0);
    return out;
}

Sheet sheet_of(const Body &body, const std::string &group) {
    Sheet out;
    out.points = body.points;
    out.anchors.resize(body.points.size());
    for (size_t i = 0; i < out.anchors.size(); ++i) out.anchors[i].point.fill(uint16_t(i));
    out.grips = body.rig.grips;
    const auto found = body.pack->groups.find(group);
    if (found != body.pack->groups.end()) out.quads = found->second;
    out.uvs = body.pack->uvs;
    return out;
}

Sheet sheet_of(const Body &body, const Garment &garment) {
    Sheet out;
    out.points = fit(garment, body.points);
    out.anchors.assign(garment.anchors.begin(), garment.anchors.begin() + std::ptrdiff_t(out.points.size()));
    for (const Anchor &a : out.anchors) out.grips.push_back(mixed({ { &body.rig.grips[a.point[0]], &body.rig.grips[a.point[1]], &body.rig.grips[a.point[2]] } }, a.share));
    for (const auto &g : garment.mesh.groups) out.quads.insert(out.quads.end(), g.second.begin(), g.second.end());
    out.uvs = garment.mesh.uvs;
    return out;
}

void hide(const std::vector<bool> &covered, Sheet *sheet) {
    const auto under = [&](uint16_t point) {
        const Anchor &a = sheet->anchors[point];
        return covered[a.point[0]] && covered[a.point[1]] && covered[a.point[2]];
    };
    sheet->quads.erase(std::remove_if(sheet->quads.begin(), sheet->quads.end(), [&](const Quad &q) {
        return under(q.v[0]) && under(q.v[1]) && under(q.v[2]) && under(q.v[3]);
    }), sheet->quads.end());
}

TriMesh solid(const Sheet &sheet) {
    TriMesh out;
    out.pos = sheet.points;
    for (const Quad &q : sheet.quads) {
        out.idx.insert(out.idx.end(), { q.v[0], q.v[1], q.v[2] });
        if (q.v[2] != q.v[3]) out.idx.insert(out.idx.end(), { q.v[0], q.v[2], q.v[3] });
    }
    return out;
}

TriMesh to_mesh(const Body &body, const Sheet &sheet) {
    TriMesh out;
    Corners corners;
    triangles(sheet, corners, &out);
    std::vector<Motion> motions(sheet.points.size());
    std::vector<V3> posed(sheet.points.size());
    std::vector<Weights> weights(sheet.points.size());
    daipar::for_rows(int(posed.size()), [&](int i) {
        const Grip &grip = sheet.grips[size_t(i)];
        motions[size_t(i)] = body.rig.motion(grip);
        weights[size_t(i)] = body.rig.weights(grip);
        posed[size_t(i)] = motions[size_t(i)](sheet.points[size_t(i)]);
    }, 256);
    const std::vector<V3> normals = normals_of(posed, sheet.quads);
    for (uint32_t p : corners.point) {
        out.pos.push_back(posed[p]);
        out.nrm.push_back(normals[p]);
        out.skin.push_back(weights[p]);
    }
    out.uv.resize(out.pos.size());
    for (const auto &c : corners.known) out.uv[c.second] = sheet.uvs[c.first.second];
    out.morphs = FaceShapes(body, sheet, posed, normals, motions).on(corners.point);
    thin_out(sheet.budget, &out);
    return out;
}

} // namespace daihuman

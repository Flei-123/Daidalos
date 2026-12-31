#include "build.hpp"

#include "layers.hpp"
#include "tessellate.hpp"

#include <algorithm>

namespace daicad {
namespace {

enum class Band { STRAIGHT, CHAMFER, FILLET };

struct Level {
    double z, inset;
    Band   above;                       /* how the face up to the next level is shaped */
    double radius = 0, centre_z = 0;    /* fillets */
};

/* Samples of each segment, shared by all levels so their points match. */
using Samples = std::vector<std::vector<double>>;

Samples sample(const Loop &loop, const Frame &frame, double tolerance) {
    const V3 zero = reference_direction(frame.normal);
    const double phase = std::atan2(dot(zero, frame.y), dot(zero, frame.x));
    Samples out;
    for (const Segment &s : loop) {
        if (!s.arc) { out.push_back({ 0, 1 }); continue; }
        const double start = std::atan2(s.a.y - s.centre.y, s.a.x - s.centre.x);
        out.push_back(arc_samples(start, s.sweep, phase, circle_facets(s.radius(), tolerance)));
    }
    return out;
}

/* The points of an offset loop; `segment_of` says which segment each edge belongs to. */
std::vector<P2> flatten(const Loop &loop, const Samples &samples, std::vector<size_t> *segment_of) {
    std::vector<P2> out;
    for (size_t s = 0; s < loop.size(); ++s)
        for (size_t i = 0; i + 1 < samples[s].size(); ++i) {
            out.push_back(loop[s].point(samples[s][i]));
            if (segment_of) segment_of->push_back(s);
        }
    return out;
}

void add_fillet_levels(std::vector<Level> &levels, double edge_z, double radius, double extra, bool top, double tolerance) {
    const int steps = std::max(3, circle_facets(radius, tolerance) / 4);
    const double centre = top ? edge_z - radius : edge_z + radius;
    for (int i = 0; i <= steps; ++i) {
        const double a = PI / 2 * (top ? i : steps - i) / steps;    /* 0 at the wall, 90 degrees at the cap */
        const double z = centre + (top ? radius : -radius) * std::sin(a);
        levels.push_back({ z, extra + radius * (1 - std::cos(a)), Band::FILLET, radius, centre });
    }
}

bool plan_levels(const Extrusion &how, double tolerance, std::vector<Level> &levels, std::string *error) {
    const double height = how.to - how.from;
    if (height <= LINEAR_TOL) { *error = "the height must be above 0"; return false; }
    if (how.bottom.size < 0 || how.top.size < 0 || how.bottom.size + how.top.size > height + LINEAR_TOL) {
        *error = "chamfers and fillets must fit into the height";
        return false;
    }
    if (how.draft != 0 && (how.bottom.size > 0 || how.top.size > 0)) {
        *error = "a draft cannot be combined with a chamfer or fillet of the same extrusion";
        return false;
    }
    if (how.bottom.size <= 0) levels.push_back({ how.from, 0, Band::STRAIGHT });
    else if (how.bottom.round) add_fillet_levels(levels, how.from, how.bottom.size, 0, false, tolerance);
    else {
        levels.push_back({ how.from, how.bottom.size, Band::CHAMFER });
        levels.push_back({ how.from + how.bottom.size, 0, Band::STRAIGHT });
    }
    if (!levels.empty()) levels.back().above = Band::STRAIGHT;
    const double far_inset = height * std::tan(how.draft);
    if (how.draft != 0) levels.back().above = Band::CHAMFER;
    if (how.top.size <= 0) levels.push_back({ how.to, far_inset, Band::STRAIGHT });
    else if (how.top.round) add_fillet_levels(levels, how.to, how.top.size, 0, true, tolerance);
    else {
        levels.push_back({ how.to - how.top.size, 0, Band::CHAMFER });
        levels.push_back({ how.to, how.top.size, Band::STRAIGHT });
    }
    return true;
}

/* Levels that coincide would make a band without height. */
void drop_repeats(std::vector<Level> &levels) {
    std::vector<Level> out;
    for (const Level &l : levels) {
        if (!out.empty() && std::fabs(l.z - out.back().z) < LINEAR_TOL && std::fabs(l.inset - out.back().inset) < LINEAR_TOL) {
            out.back() = l;
            continue;
        }
        out.push_back(l);
    }
    levels = out;
}

bool plane_through(V3 a, V3 b, V3 c, Surface &out) {
    const V3 n = cross(sub(b, a), sub(c, a));
    if (length(n) < 1e-12) return false;
    out = Surface{ Surface::PLANE, a, normalise(n) };
    return true;
}

/* The face a segment of the outline makes between two levels. */
bool wall_surface(const Frame &frame, const Segment &base, const Segment &low, const Segment &high,
                  const Level &from, const Level &to, Surface &out, std::string *error) {
    const double radius = from.radius;
    if (!base.arc) {
        if (from.above == Band::FILLET) {
            const P2 u = base.tangent(0), inward{ -u.y, u.x }, at = base.a + inward * radius;
            const V3 along = add(mul(frame.x, u.x), mul(frame.y, u.y));
            out = Surface{ Surface::CYLINDER, frame.at(at.x, at.y, from.centre_z), along, radius };
            return true;
        }
        const V3 a = frame.at(low.a.x, low.a.y, from.z), b = frame.at(low.b.x, low.b.y, from.z);
        if (plane_through(a, b, frame.at(high.b.x, high.b.y, to.z), out) ||
            plane_through(a, b, frame.at(high.a.x, high.a.y, to.z), out))
            return true;
        *error = "a face of the extrusion has no area";
        return false;
    }
    const double way = base.sweep > 0 ? 1 : -1, full = base.radius();
    const double r0 = full - way * from.inset, r1 = full - way * to.inset;
    if (from.above == Band::FILLET) {
        const double major = full - way * radius;
        const V3 centre = frame.at(base.centre.x, base.centre.y, from.centre_z);
        if (major < -LINEAR_TOL) { *error = "the fillet is larger than an arc of the outline"; return false; }
        if (major < LINEAR_TOL) out = Surface{ Surface::SPHERE, centre, frame.normal, radius };
        else out = Surface{ Surface::TORUS, centre, frame.normal, major, radius };
        return true;
    }
    if (std::fabs(r1 - r0) < LINEAR_TOL) {
        out = Surface{ Surface::CYLINDER, frame.at(base.centre.x, base.centre.y), frame.normal, r0 };
        return true;
    }
    const double apex = from.z + r0 * (to.z - from.z) / (r0 - r1);
    const V3 opening = (r1 - r0) / (to.z - from.z) > 0 ? frame.normal : mul(frame.normal, -1);
    out = Surface{ Surface::CONE, frame.at(base.centre.x, base.centre.y, apex), opening, 0, 0,
                   std::atan(std::fabs((r1 - r0) / (to.z - from.z))) };
    return true;
}

bool extrude_region(const Build &build, const Sketch &sketch, const Region &region,
                    const std::vector<Level> &levels, Body &out, std::string *error) {
    const Frame &frame = sketch.frame;
    std::vector<const Loop *> loops{ &region.outline };
    for (const Loop &h : region.holes) loops.push_back(&h);
    Layers mesh;
    mesh.rings.assign(levels.size(), Rings(loops.size()));
    mesh.tags.assign(levels.size() - 1, std::vector<std::vector<int>>(loops.size()));
    mesh.first_flat.resize(loops.size());
    mesh.last_flat.resize(loops.size());
    for (size_t l = 0; l < loops.size(); ++l) {
        const Samples samples = sample(*loops[l], frame, build.tolerance);
        std::vector<Loop> insets(levels.size());
        std::vector<size_t> segment_of;
        for (size_t k = 0; k < levels.size(); ++k) {
            if (!offset(*loops[l], levels[k].inset, insets[k], error)) return false;
            segment_of.clear();
            const std::vector<P2> flat = flatten(insets[k], samples, &segment_of);
            for (P2 p : flat) mesh.rings[k][l].push_back(frame.at(p.x, p.y, levels[k].z));
            if (k == 0) mesh.first_flat[l] = flat;
            if (k + 1 == levels.size()) mesh.last_flat[l] = flat;
        }
        for (size_t k = 0; k + 1 < levels.size(); ++k) {
            std::vector<int> tag_of(loops[l]->size());
            for (size_t s = 0; s < loops[l]->size(); ++s) {
                Surface face;
                if (!wall_surface(frame, (*loops[l])[s], insets[k][s], insets[k + 1][s], levels[k], levels[k + 1], face, error))
                    return false;
                tag_of[s] = build.table.tag(face);
            }
            for (size_t s : segment_of) mesh.tags[k][l].push_back(tag_of[s]);
        }
    }
    mesh.first_tag = build.table.tag({ Surface::PLANE, frame.at(0, 0, levels.front().z), frame.normal });
    mesh.last_tag = build.table.tag({ Surface::PLANE, frame.at(0, 0, levels.back().z), frame.normal });
    return mesh_layers(mesh, out, error);
}

}  // namespace

bool extrude(const Build &build, const Sketch &sketch, const Extrusion &how, Body &out, std::string *error) {
    std::vector<Level> levels;
    if (!plan_levels(how, build.tolerance, levels, error)) return false;
    drop_repeats(levels);
    for (const Region &region : sketch.regions) {
        Body one;
        if (!extrude_region(build, sketch, region, levels, one, error)) return false;
        gather(out, one);
    }
    return true;
}

}  // namespace daicad

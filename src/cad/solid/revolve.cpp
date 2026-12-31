#include "build.hpp"

#include "layers.hpp"
#include "tessellate.hpp"

#include <algorithm>

namespace daicad {
namespace {

std::vector<P2> flatten(const Loop &loop, double tolerance, std::vector<size_t> *segment_of) {
    std::vector<P2> out;
    for (size_t s = 0; s < loop.size(); ++s) {
        const Segment &edge = loop[s];
        std::vector<double> samples{ 0, 1 };
        if (edge.arc) {
            const double start = std::atan2(edge.a.y - edge.centre.y, edge.a.x - edge.centre.x);
            samples = arc_samples(start, edge.sweep, 0, circle_facets(edge.radius(), tolerance));
        }
        for (size_t i = 0; i + 1 < samples.size(); ++i) {
            P2 p = edge.point(samples[i]);
            if (std::fabs(p.x) < LINEAR_TOL) p.x = 0;      /* on the axis: the same point at every angle */
            out.push_back(p);
            segment_of->push_back(s);
        }
    }
    return out;
}

bool on_axis(const Segment &s) { return !s.arc && std::fabs(s.a.x) < LINEAR_TOL && std::fabs(s.b.x) < LINEAR_TOL; }

bool revolve_region(const Build &build, const Region &region, const Axis &axis, double from, double turn_by,
                    Body &out, std::string *error) {
    std::vector<const Loop *> loops{ &region.outline };
    for (const Loop &h : region.holes) loops.push_back(&h);
    const V3 up = normalise(axis.direction), side = cross(up, axis.zero);
    const auto place = [&](P2 p, double angle) {
        const V3 out_way = add(mul(axis.zero, std::cos(angle)), mul(side, std::sin(angle)));
        return add(axis.origin, add(mul(up, p.y), mul(out_way, p.x)));
    };
    std::vector<std::vector<P2>> flat(loops.size());
    std::vector<std::vector<int>> tags(loops.size());
    double widest = 0;
    for (size_t l = 0; l < loops.size(); ++l) {
        std::vector<size_t> segment_of;
        flat[l] = flatten(*loops[l], build.tolerance, &segment_of);
        for (P2 p : flat[l]) {
            if (p.x < 0) { *error = "the profile of a revolution must not cross the axis"; return false; }
            widest = std::max(widest, p.x);
        }
        std::vector<int> tag_of(loops[l]->size(), -1);
        for (size_t s = 0; s < loops[l]->size(); ++s) {
            const Segment &edge = (*loops[l])[s];
            if (on_axis(edge)) continue;
            Surface face;
            if (!meridian_surface(edge, axis.origin, up, face, error)) return false;
            /* Halves of a closed profile circle stay separate faces. */
            tag_of[s] = build.table.tag(face, face.kind == Surface::TORUS ? (int)s : 0);
        }
        for (size_t s : segment_of) tags[l].push_back(std::max(tag_of[s], 0));
    }
    Layers mesh;
    mesh.closed = std::fabs(turn_by) > TAU - 1e-9;
    const V3 canonical_zero = reference_direction(up);
    const double phase = std::atan2(dot(canonical_zero, side), dot(canonical_zero, axis.zero));
    const int facets = circle_facets(widest, build.tolerance);
    std::vector<double> angles;
    if (mesh.closed)
        for (int k = 0; k < facets; ++k) angles.push_back(phase + TAU * k / facets);
    else
        for (double t : arc_samples(from, turn_by, phase, facets)) angles.push_back(from + turn_by * t);
    for (double angle : angles) {
        Rings rings(loops.size());
        for (size_t l = 0; l < loops.size(); ++l)
            for (P2 p : flat[l]) rings[l].push_back(place(p, angle));
        mesh.rings.push_back(rings);
    }
    mesh.tags.assign(mesh.closed ? angles.size() : angles.size() - 1, tags);
    mesh.first_flat = mesh.last_flat = flat;
    if (!mesh.closed) {
        const auto meridian = [&](double angle) {
            const V3 across = sub(mul(side, std::cos(angle)), mul(axis.zero, std::sin(angle)));
            return build.table.tag({ Surface::PLANE, axis.origin, across });
        };
        mesh.first_tag = meridian(angles.front());
        mesh.last_tag = meridian(angles.back());
    }
    return mesh_layers(mesh, out, error);
}

}  // namespace

bool meridian_surface(const Segment &s, V3 origin, V3 axis, Surface &out, std::string *error) {
    const auto on = [&](double height) { return add(origin, mul(axis, height)); };
    if (s.arc) {
        const double tube = s.radius(), major = s.centre.x;
        if (std::fabs(major) < LINEAR_TOL) out = Surface{ Surface::SPHERE, on(s.centre.y), axis, tube };
        else if (major >= tube - LINEAR_TOL) out = Surface{ Surface::TORUS, on(s.centre.y), axis, major, tube };
        else { *error = "an arc that close to the axis would make a self crossing surface"; return false; }
        return true;
    }
    const double dr = s.b.x - s.a.x, dh = s.b.y - s.a.y;
    if (std::fabs(dr) < LINEAR_TOL) out = Surface{ Surface::CYLINDER, origin, axis, s.a.x };
    else if (std::fabs(dh) < LINEAR_TOL) out = Surface{ Surface::PLANE, on(s.a.y), axis };
    else {
        const double apex = s.a.y - s.a.x * dh / dr;
        out = Surface{ Surface::CONE, on(apex), dr * dh > 0 ? axis : mul(axis, -1), 0, 0, std::atan(std::fabs(dr / dh)) };
    }
    return true;
}

bool revolve(const Build &build, const std::vector<Region> &regions, const Axis &axis, double from, double turn_by,
             Body &out, std::string *error) {
    if (std::fabs(turn_by) < 1e-6 || std::fabs(turn_by) > TAU + 1e-9) { *error = "the angle must be within 360 degrees"; return false; }
    for (const Region &region : regions) {
        Body one;
        if (!revolve_region(build, region, axis, from, turn_by, one, error)) return false;
        gather(out, one);
    }
    return true;
}

}  // namespace daicad

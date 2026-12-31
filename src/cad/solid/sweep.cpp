#include "build.hpp"

#include "layers.hpp"
#include "tessellate.hpp"

#include <algorithm>

namespace daicad {
namespace {

const double TANGENT_SINE = 1e-6;

/* The profile as points, each edge knowing its segment. */
struct Flat {
    std::vector<const Loop *> loops;
    std::vector<std::vector<P2>> points;
    std::vector<std::vector<size_t>> segment_of;
};

Flat flatten(const Region &region, double tolerance) {
    Flat flat;
    flat.loops.push_back(&region.outline);
    for (const Loop &h : region.holes) flat.loops.push_back(&h);
    for (const Loop *loop : flat.loops) {
        std::vector<P2> points;
        std::vector<size_t> segment_of;
        for (size_t s = 0; s < loop->size(); ++s) {
            const Segment &edge = (*loop)[s];
            const int steps = edge.arc ? std::max(1, (int)std::ceil(std::fabs(edge.sweep) / TAU *
                                                              circle_facets(edge.radius(), tolerance)))
                                       : 1;
            for (int i = 0; i < steps; ++i) {
                points.push_back(edge.point((double)i / steps));
                segment_of.push_back(s);
            }
        }
        flat.points.push_back(points);
        flat.segment_of.push_back(segment_of);
    }
    return flat;
}

/* Where the profile currently is: its own plane, square to the path. */
struct Carrier {
    Frame at;
    V3 point(P2 p) const { return at.at(p.x, p.y); }
    V3 direction(P2 d) const { return add(mul(at.x, d.x), mul(at.y, d.y)); }
    void move(const Rigid &by) {
        at.origin = by.point(at.origin);
        at.x = by.direction(at.x);
        at.y = by.direction(at.y);
        at.normal = by.direction(at.normal);
    }
};

bool straight_face(const Carrier &c, const Segment &edge, double length_of_path, Surface &out) {
    if (edge.arc) {
        out = Surface{ Surface::CYLINDER, c.point(edge.centre), c.at.normal, edge.radius() };
        return true;
    }
    const V3 a = c.point(edge.a), b = c.point(edge.b);
    const V3 n = cross(sub(b, a), mul(c.at.normal, length_of_path));
    out = Surface{ Surface::PLANE, a, normalise(n) };
    return length(n) > 1e-12;
}

/* An arc of the path turns the profile about an axis lying in its own plane. */
bool bent_face(const Carrier &c, const Segment &edge, V3 centre, V3 axis, Surface &out, std::string *error) {
    const V3 radial = normalise(sub(c.at.origin, centre));
    const auto meridian = [&](P2 p) {
        const V3 q = sub(c.point(p), centre);
        return P2{ dot(q, radial), dot(q, axis) };
    };
    Segment turned = edge;
    turned.a = meridian(edge.a);
    turned.b = meridian(edge.b);
    if (edge.arc) turned.centre = meridian(edge.centre);
    return meridian_surface(turned, centre, axis, out, error);
}

struct Sweeper {
    const Build &build;
    const Flat  &flat;
    Layers       mesh;
    Carrier      carrier;
    double       reach = 0;     /* how far the profile spreads from the path */

    Rings rings_at(const Carrier &c) const {
        Rings out(flat.points.size());
        for (size_t l = 0; l < flat.points.size(); ++l)
            for (P2 p : flat.points[l]) out[l].push_back(c.point(p));
        return out;
    }

    void band(const std::vector<std::vector<int>> &tags_of_segment) {
        std::vector<std::vector<int>> edges(flat.points.size());
        for (size_t l = 0; l < flat.points.size(); ++l)
            for (size_t s : flat.segment_of[l]) edges[l].push_back(tags_of_segment[l][s]);
        mesh.tags.push_back(edges);
    }

    bool step(const Segment &path, const Frame &plane, size_t index, std::string *error) {
        const V3 axis = plane.normal;
        const V3 centre = path.arc ? plane.at(path.centre.x, path.centre.y) : v3(0, 0, 0);
        std::vector<std::vector<int>> tags(flat.loops.size());
        for (size_t l = 0; l < flat.loops.size(); ++l)
            for (size_t s = 0; s < flat.loops[l]->size(); ++s) {
                const Segment &edge = (*flat.loops[l])[s];
                Surface face;
                if (path.arc) {
                    if (!bent_face(carrier, edge, centre, axis, face, error)) return false;
                } else if (!straight_face(carrier, edge, length2(path.b - path.a), face)) {
                    *error = "a face of the sweep has no area";
                    return false;
                }
                const bool torus = face.kind == Surface::TORUS;
                tags[l].push_back(build.table.tag(face, torus ? (int)(index * 64 + s) : 0));
            }
        if (!path.arc) {
            const P2 d = path.b - path.a;
            carrier.move(rigid(v3(0, 0, 0), add(mul(plane.x, d.x), mul(plane.y, d.y))));
            mesh.rings.push_back(rings_at(carrier));
            band(tags);
            return true;
        }
        const double bend = path.radius();
        if (bend <= reach + LINEAR_TOL) { *error = "the path bends tighter than the profile is wide"; return false; }
        const int facets = circle_facets(bend + reach, build.tolerance);
        const int steps = std::max(1, (int)std::ceil(std::fabs(path.sweep) / TAU * facets));
        const Carrier start = carrier;
        for (int i = 1; i <= steps; ++i) {
            const double angle = path.sweep * i / steps;
            carrier = start;
            carrier.at.origin = turn(start.at.origin, centre, axis, angle);
            for (V3 *d : { &carrier.at.x, &carrier.at.y, &carrier.at.normal }) *d = turn(*d, v3(0, 0, 0), axis, angle);
            mesh.rings.push_back(rings_at(carrier));
            band(tags);
        }
        return true;
    }
};

bool check_path(const Loop &path, std::string *error) {
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const P2 in = path[i].tangent(1), on = path[i + 1].tangent(0);
        if (std::fabs(cross2(in, on)) > TANGENT_SINE || dot2(in, on) < 0) {
            *error = "the segments of a sweep path must run into each other tangentially: round its corners";
            return false;
        }
    }
    return true;
}

bool sweep_region(const Build &build, const Region &region, const Frame &plane, const Loop &path,
                  Body &out, std::string *error) {
    const Flat flat = flatten(region, build.tolerance);
    Sweeper s{ build, flat, {}, {}, 0 };
    const P2 t = path.front().tangent(0);
    Frame &at = s.carrier.at;
    at.origin = plane.at(path.front().a.x, path.front().a.y);
    at.normal = add(mul(plane.x, t.x), mul(plane.y, t.y));
    at.y = plane.normal;                        /* profile y leaves the path plane ... */
    at.x = cross(at.y, at.normal);              /* ... profile x stays in it, left of travel */
    for (const std::vector<P2> &loop : flat.points)
        for (P2 p : loop) s.reach = std::max(s.reach, std::fabs(p.x));
    s.mesh.rings.push_back(s.rings_at(s.carrier));
    const Carrier first = s.carrier;
    for (size_t i = 0; i < path.size(); ++i)
        if (!s.step(path[i], plane, i, error)) return false;
    const P2 end = path.back().tangent(1);
    s.mesh.closed = length2(path.back().b - path.front().a) < LINEAR_TOL && std::fabs(cross2(end, t)) < TANGENT_SINE &&
                    dot2(end, t) > 0;
    if (s.mesh.closed) s.mesh.rings.pop_back();
    else {
        s.mesh.first_flat = s.mesh.last_flat = flat.points;
        s.mesh.first_tag = build.table.tag({ Surface::PLANE, first.at.origin, first.at.normal });
        s.mesh.last_tag = build.table.tag({ Surface::PLANE, s.carrier.at.origin, s.carrier.at.normal });
    }
    return mesh_layers(s.mesh, out, error);
}

}  // namespace

bool sweep(const Build &build, const std::vector<Region> &regions, const Frame &plane, const Loop &path,
           Body &out, std::string *error) {
    if (path.empty() || !check_path(path, error)) return false;
    for (const Region &region : regions) {
        Body one;
        if (!sweep_region(build, region, plane, path, one, error)) return false;
        gather(out, one);
    }
    return true;
}

}  // namespace daicad

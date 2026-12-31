#include "step_solid.hpp"

#include <algorithm>

namespace daicad {
namespace {

/* Writes one part's vertices, edges and surfaces once, shared by their faces. */
class Topology {
public:
    Topology(StepText &out, const Brep &brep) : out_(out), brep_(brep) { write_shared(); }

    int surface(const Surface &s) {
        const std::string at = step_ref(out_.placement(s.origin, s.axis, reference_direction(s.axis)));
        switch (s.kind) {
        case Surface::PLANE: return out_.add("PLANE(''," + at + ")");
        case Surface::CYLINDER: return out_.add("CYLINDRICAL_SURFACE(''," + at + "," + step_real(s.radius) + ")");
        case Surface::CONE: return out_.add("CONICAL_SURFACE(''," + at + ",0.," + step_real(s.half_angle) + ")");
        case Surface::SPHERE: return out_.add("SPHERICAL_SURFACE(''," + at + "," + step_real(s.radius) + ")");
        default: return out_.add("TOROIDAL_SURFACE(''," + at + "," + step_real(s.radius) + "," + step_real(s.minor) + ")");
        }
    }

    int curve(const Edge &e) {
        const Curve &c = e.curve;
        if (c.kind == Curve::CIRCLE)
            return out_.add("CIRCLE(''," + step_ref(out_.placement(c.centre, c.axis, c.xdir)) + "," + step_real(c.radius) + ")");
        if (c.kind == Curve::ELLIPSE)
            return out_.add("ELLIPSE(''," + step_ref(out_.placement(c.centre, c.axis, c.xdir)) + "," + step_real(c.radius) + "," + step_real(c.minor) + ")");
        if (c.kind == Curve::SPLINE) return spline(c);
        const V3 from = brep_.vertices[(size_t)e.start], along = sub(brep_.vertices[(size_t)e.end], from);
        const int p = out_.point(from), d = out_.direction(normalise(along));
        const int v = out_.add("VECTOR(''," + step_ref(d) + ",1.)");
        return out_.add("LINE(''," + step_ref(p) + "," + step_ref(v) + ")");
    }

    int spline(const Curve &c) {
        std::vector<int> control;
        for (const V3 &p : c.control) control.push_back(out_.point(p));
        std::string counts, knots;
        for (size_t i = 0; i < c.knots.size();) {
            size_t j = i;
            while (j < c.knots.size() && c.knots[j] == c.knots[i]) ++j;
            counts += (counts.empty() ? "" : ",") + std::to_string(j - i);
            knots += (knots.empty() ? "" : ",") + step_real(c.knots[i]);
            i = j;
        }
        return out_.add("B_SPLINE_CURVE_WITH_KNOTS('',3," + step_list(control) + ",.UNSPECIFIED.,.F.,.F.,(" + counts + "),(" +
                   knots + "),.UNSPECIFIED.)");
    }

    void write_shared() {
        for (const V3 &v : brep_.vertices) vertex_ids_.push_back(out_.add("VERTEX_POINT(''," + step_ref(out_.point(v)) + ")"));
        for (const Edge &e : brep_.edges) {
            const int shape = curve(e);
            edge_ids_.push_back(out_.add("EDGE_CURVE(''," + step_ref(vertex_ids_[(size_t)e.start]) + "," +
                                    step_ref(vertex_ids_[(size_t)e.end]) + "," + step_ref(shape) + ",.T.)"));
        }
        for (const Surface &s : brep_.surfaces) surface_ids_.push_back(surface(s));
    }

    int face(const Face &f) {
        std::vector<int> bounds;
        for (size_t l = 0; l < f.loops.size(); ++l) {
            std::vector<int> uses;
            for (const EdgeUse &u : f.loops[l])
                uses.push_back(out_.add("ORIENTED_EDGE('',*,*," + step_ref(edge_ids_[(size_t)u.edge]) + "," +
                                   (u.forward ? ".T." : ".F.") + ")"));
            const int loop = out_.add("EDGE_LOOP(''," + step_list(uses) + ")");
            bounds.push_back(out_.add(std::string(l ? "FACE_BOUND" : "FACE_OUTER_BOUND") + "(''," + step_ref(loop) + ",.T.)"));
        }
        return out_.add("ADVANCED_FACE(''," + step_list(bounds) + "," + step_ref(surface_ids_[(size_t)f.surface]) + "," +
                   (f.outward ? ".T." : ".F.") + ")");
    }

    int shell(const Shell &s) {
        std::vector<int> faces;
        for (int f : s.faces) faces.push_back(face(brep_.faces[(size_t)f]));
        return out_.add("CLOSED_SHELL(''," + step_list(faces) + ")");
    }

private:
    StepText &out_;
    const Brep &brep_;
    std::vector<int> vertex_ids_, edge_ids_, surface_ids_;
};

/* The solid of an outer shell that holds the cavity: the only one there is, or the
 * first whose box contains it. */
size_t host_of(const Brep &brep, const Shell &cavity, const std::vector<const Shell *> &outer) {
    const auto corner_of = [&brep](const Shell &s) {
        return brep.vertices[(size_t)brep.edges[(size_t)brep.faces[(size_t)s.faces[0]].loops[0][0].edge].start];
    };
    const V3 inside = corner_of(cavity);
    for (size_t i = 0; i < outer.size(); ++i) {
        V3 low = corner_of(*outer[i]), high = low;
        for (int f : outer[i]->faces)
            for (const auto &loop : brep.faces[(size_t)f].loops)
                for (const EdgeUse &u : loop) {
                    const V3 p = brep.vertices[(size_t)brep.edges[(size_t)u.edge].start];
                    low = v3(std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z));
                    high = v3(std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z));
                }
        if (inside.x >= low.x && inside.y >= low.y && inside.z >= low.z && inside.x <= high.x && inside.y <= high.y &&
            inside.z <= high.z)
            return i;
    }
    return 0;
}

}  // namespace

std::vector<int> write_step_solids(StepText &out, const Brep &brep, const std::string &name) {
    Topology topology(out, brep);
    std::vector<const Shell *> outer, cavities;
    for (const Shell &s : brep.shells) (s.cavity ? cavities : outer).push_back(&s);
    std::vector<std::vector<int>> voids(outer.size());
    for (const Shell *c : cavities) {
        const int shell = topology.shell(*c);
        voids[host_of(brep, *c, outer)].push_back(out.add("ORIENTED_CLOSED_SHELL('',*," + step_ref(shell) + ",.T.)"));
    }
    std::vector<int> made;
    for (size_t i = 0; i < outer.size(); ++i) {
        const int shell = topology.shell(*outer[i]);
        made.push_back(voids[i].empty()
                          ? out.add("MANIFOLD_SOLID_BREP(" + step_quoted(name) + "," + step_ref(shell) + ")")
                          : out.add("BREP_WITH_VOIDS(" + step_quoted(name) + "," + step_ref(shell) + "," + step_list(voids[i]) + ")"));
    }
    return made;
}

}  // namespace daicad

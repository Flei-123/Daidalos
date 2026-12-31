// ISO 10303-21 with the AP214 schema: one product holding a boundary representation.
#include "export.hpp"

#include <cstdio>
#include <initializer_list>

namespace daicad {
namespace {

std::string real(double v) {
    if (std::fabs(v) < 1e-11) v = 0;
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.12G", v);
    std::string s = buffer;
    /* A real of this format always has its decimal point. */
    if (s.find('.') == std::string::npos) {
        const size_t e = s.find('E');
        s.insert(e == std::string::npos ? s.size() : e, ".");
    }
    return s;
}

std::string quoted(const std::string &text) {
    std::string s = "'";
    for (char c : text) {
        if (c == '\'') s += "''";
        else s += (c >= 32 && c < 127 && c != '\\') ? c : '_';
    }
    return s + "'";
}

std::string ref(int id) { return "#" + std::to_string(id); }

std::string list(const std::vector<int> &ids) {
    std::string s = "(";
    for (size_t i = 0; i < ids.size(); ++i) s += (i ? "," : "") + ref(ids[i]);
    return s + ")";
}

class Step {
public:
    explicit Step(const Brep &brep) : brep_(brep) {}

    int add(const std::string &entity) {
        data_ += ref(++last_) + "=" + entity + ";\n";
        return last_;
    }

    const std::string &data() const { return data_; }

    int point(V3 p) { return add("CARTESIAN_POINT('',(" + real(p.x) + "," + real(p.y) + "," + real(p.z) + "))"); }
    int direction(V3 d) { return add("DIRECTION('',(" + real(d.x) + "," + real(d.y) + "," + real(d.z) + "))"); }
    int placement(V3 at, V3 axis, V3 x) {
        const int p = point(at), a = direction(axis), r = direction(x);
        return add("AXIS2_PLACEMENT_3D(''," + ref(p) + "," + ref(a) + "," + ref(r) + ")");
    }

    int surface(const Surface &s) {
        const std::string at = ref(placement(s.origin, s.axis, reference_direction(s.axis)));
        switch (s.kind) {
        case Surface::PLANE: return add("PLANE(''," + at + ")");
        case Surface::CYLINDER: return add("CYLINDRICAL_SURFACE(''," + at + "," + real(s.radius) + ")");
        case Surface::CONE: return add("CONICAL_SURFACE(''," + at + ",0.," + real(s.half_angle) + ")");
        case Surface::SPHERE: return add("SPHERICAL_SURFACE(''," + at + "," + real(s.radius) + ")");
        default: return add("TOROIDAL_SURFACE(''," + at + "," + real(s.radius) + "," + real(s.minor) + ")");
        }
    }

    int curve(const Edge &e) {
        const Curve &c = e.curve;
        if (c.kind == Curve::CIRCLE)
            return add("CIRCLE(''," + ref(placement(c.centre, c.axis, c.xdir)) + "," + real(c.radius) + ")");
        if (c.kind == Curve::ELLIPSE)
            return add("ELLIPSE(''," + ref(placement(c.centre, c.axis, c.xdir)) + "," + real(c.radius) + "," + real(c.minor) + ")");
        if (c.kind == Curve::SPLINE) return spline(c);
        const V3 from = brep_.vertices[(size_t)e.start], along = sub(brep_.vertices[(size_t)e.end], from);
        const int p = point(from), d = direction(normalise(along));
        const int v = add("VECTOR(''," + ref(d) + ",1.)");
        return add("LINE(''," + ref(p) + "," + ref(v) + ")");
    }

    int spline(const Curve &c) {
        std::vector<int> control;
        for (const V3 &p : c.control) control.push_back(point(p));
        std::string counts, knots;
        for (size_t i = 0; i < c.knots.size();) {
            size_t j = i;
            while (j < c.knots.size() && c.knots[j] == c.knots[i]) ++j;
            counts += (counts.empty() ? "" : ",") + std::to_string(j - i);
            knots += (knots.empty() ? "" : ",") + real(c.knots[i]);
            i = j;
        }
        return add("B_SPLINE_CURVE_WITH_KNOTS('',3," + list(control) + ",.UNSPECIFIED.,.F.,.F.,(" + counts + "),(" +
                   knots + "),.UNSPECIFIED.)");
    }

    /* Vertices, edges and surfaces are written once and shared by their faces. */
    void topology() {
        for (const V3 &v : brep_.vertices) vertex_ids_.push_back(add("VERTEX_POINT(''," + ref(point(v)) + ")"));
        for (const Edge &e : brep_.edges) {
            const int shape = curve(e);
            edge_ids_.push_back(add("EDGE_CURVE(''," + ref(vertex_ids_[(size_t)e.start]) + "," +
                                    ref(vertex_ids_[(size_t)e.end]) + "," + ref(shape) + ",.T.)"));
        }
        for (const Surface &s : brep_.surfaces) surface_ids_.push_back(surface(s));
    }

    int face(const Face &f) {
        std::vector<int> bounds;
        for (size_t l = 0; l < f.loops.size(); ++l) {
            std::vector<int> uses;
            for (const EdgeUse &u : f.loops[l])
                uses.push_back(add("ORIENTED_EDGE('',*,*," + ref(edge_ids_[(size_t)u.edge]) + "," +
                                   (u.forward ? ".T." : ".F.") + ")"));
            const int loop = add("EDGE_LOOP(''," + list(uses) + ")");
            bounds.push_back(add(std::string(l ? "FACE_BOUND" : "FACE_OUTER_BOUND") + "(''," + ref(loop) + ",.T.)"));
        }
        return add("ADVANCED_FACE(''," + list(bounds) + "," + ref(surface_ids_[(size_t)f.surface]) + "," +
                   (f.outward ? ".T." : ".F.") + ")");
    }

    int shell(const Shell &s) {
        std::vector<int> faces;
        for (int f : s.faces) faces.push_back(face(brep_.faces[(size_t)f]));
        return add("CLOSED_SHELL(''," + list(faces) + ")");
    }

private:
    const Brep &brep_;
    std::string data_;
    int last_ = 0;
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

std::vector<int> solids(Step &step, const Brep &brep, const std::string &name) {
    std::vector<const Shell *> outer, cavities;
    for (const Shell &s : brep.shells) (s.cavity ? cavities : outer).push_back(&s);
    std::vector<std::vector<int>> voids(outer.size());
    for (const Shell *c : cavities) {
        const int shell = step.shell(*c);
        voids[host_of(brep, *c, outer)].push_back(step.add("ORIENTED_CLOSED_SHELL('',*," + ref(shell) + ",.T.)"));
    }
    std::vector<int> out;
    for (size_t i = 0; i < outer.size(); ++i) {
        const int shell = step.shell(*outer[i]);
        out.push_back(voids[i].empty()
                          ? step.add("MANIFOLD_SOLID_BREP(" + quoted(name) + "," + ref(shell) + ")")
                          : step.add("BREP_WITH_VOIDS(" + quoted(name) + "," + ref(shell) + "," + list(voids[i]) + ")"));
    }
    return out;
}

}  // namespace

bool write_step(const Part &part, const std::string &path, std::string *error) {
    Step step(part.brep);
    const std::string name = quoted(part.name);
    const int app = step.add("APPLICATION_CONTEXT('core data for automotive mechanical design processes')");
    step.add("APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000," + ref(app) + ")");
    const int context = step.add("PRODUCT_CONTEXT(''," + ref(app) + ",'mechanical')");
    const int product = step.add("PRODUCT(" + name + "," + name + ",'',(" + ref(context) + "))");
    const int formation = step.add("PRODUCT_DEFINITION_FORMATION('',''," + ref(product) + ")");
    const int design = step.add("PRODUCT_DEFINITION_CONTEXT('part definition'," + ref(app) + ",'design')");
    const int definition = step.add("PRODUCT_DEFINITION('design',''," + ref(formation) + "," + ref(design) + ")");
    const int shape = step.add("PRODUCT_DEFINITION_SHAPE('',''," + ref(definition) + ")");
    const int mm = step.add("(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.))");
    const int radian = step.add("(NAMED_UNIT(*)PLANE_ANGLE_UNIT()SI_UNIT($,.RADIAN.))");
    const int solid_angle = step.add("(NAMED_UNIT(*)SI_UNIT($,.STERADIAN.)SOLID_ANGLE_UNIT())");
    const int accuracy = step.add("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-05)," + ref(mm) +
                                  ",'distance_accuracy_value','confusion accuracy')");
    const int space = step.add("(GEOMETRIC_REPRESENTATION_CONTEXT(3)GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((" +
                               ref(accuracy) + "))GLOBAL_UNIT_ASSIGNED_CONTEXT((" + ref(mm) + "," + ref(radian) + "," +
                               ref(solid_angle) + "))REPRESENTATION_CONTEXT('Context #1','3D'))");
    step.topology();
    std::vector<int> items{ step.placement(v3(0, 0, 0), v3(0, 0, 1), v3(1, 0, 0)) };
    for (int solid : solids(step, part.brep, part.name)) items.push_back(solid);
    const int representation =
        step.add("ADVANCED_BREP_SHAPE_REPRESENTATION(" + name + "," + list(items) + "," + ref(space) + ")");
    step.add("SHAPE_DEFINITION_REPRESENTATION(" + ref(shape) + "," + ref(representation) + ")");
    const std::string text = "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('Daidalos CAD part'),'2;1');\nFILE_NAME(" + name +
                             ",'',(''),(''),'Daidalos','Daidalos','');\n"
                             "FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n" +
                             step.data() + "ENDSEC;\nEND-ISO-10303-21;\n";
    return write_file(path, text, error);
}

}  // namespace daicad

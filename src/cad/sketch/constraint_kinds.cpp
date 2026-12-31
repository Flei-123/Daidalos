#include "constraint_kinds.hpp"

#include "../geometry.hpp"

namespace daicad {
namespace {

using R = std::vector<double>;
using Refs = std::vector<std::string>;

struct Context {
    const Constrained &s;
    const Constraint &c;
};

bool is_point(const Context &k, size_t i) { return k.s.points.count(k.c.refs[i]) != 0; }
bool is_line(const Context &k, size_t i) { return k.s.lines.count(k.c.refs[i]) != 0; }
bool is_circle(const Context &k, size_t i) { return k.s.circles.count(k.c.refs[i]) != 0; }

struct Line { P2 a, b, u; };
Line line_of(const Constrained &s, const R &x, const std::string &name) {
    const LineRef &l = s.lines.at(name);
    const P2 a = s.point(x, l.a), b = s.point(x, l.b);
    return { a, b, unit2(b - a) };
}

struct Circle { P2 centre; double radius; };
Circle circle_of(const Constrained &s, const R &x, const std::string &name) {
    const CircleRef &c = s.circles.at(name);
    return { s.point(x, c.centre), s.radius(x, c) };
}

double offside(const Line &l, P2 p) { return cross2(l.u, p - l.a); }
double side(double v) { return v < 0 ? -1.0 : 1.0; }

bool fix(const Context &k, Residuals &out) {
    if (!is_point(k, 0)) return false;
    const Constrained &s = k.s;
    const std::string p = k.c.refs[0];
    const P2 at{ k.c.value, k.c.value2 };
    out = [&s, p, at](const R &x, R &r) {
        const P2 d = s.point(x, p) - at;
        r.push_back(d.x);
        r.push_back(d.y);
    };
    return true;
}

/* horizontal, vertical, length: one line */
template <int WHICH>
bool one_line(const Context &k, Residuals &out) {
    if (!is_line(k, 0)) return false;
    const Constrained &s = k.s;
    const std::string name = k.c.refs[0];
    const double value = k.c.value;
    out = [&s, name, value](const R &x, R &r) {
        const Line l = line_of(s, x, name);
        r.push_back(WHICH == 0 ? l.b.y - l.a.y : WHICH == 1 ? l.b.x - l.a.x : length2(l.b - l.a) - value);
    };
    return true;
}

bool distance(const Context &k, Residuals &out) {
    if (!is_point(k, 0)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    const double value = k.c.value;
    if (is_point(k, 1)) {
        out = [&s, a, b, value](const R &x, R &r) { r.push_back(length2(s.point(x, b) - s.point(x, a)) - value); };
        return true;
    }
    if (!is_line(k, 1)) return false;
    /* The point stays on the side of the line it was drawn on. */
    const double drawn = side(offside(line_of(s, s.guess, b), s.point(s.guess, a)));
    out = [&s, a, b, value, drawn](const R &x, R &r) {
        r.push_back(drawn * offside(line_of(s, x, b), s.point(x, a)) - value);
    };
    return true;
}

template <int AXIS>
bool along_axis(const Context &k, Residuals &out) {
    if (!is_point(k, 0) || !is_point(k, 1)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    const double value = k.c.value;
    out = [&s, a, b, value](const R &x, R &r) {
        const P2 d = s.point(x, b) - s.point(x, a);
        r.push_back((AXIS == 0 ? d.x : d.y) - value);
    };
    return true;
}

template <int DIVISOR>
bool radius(const Context &k, Residuals &out) {
    if (!is_circle(k, 0)) return false;
    const Constrained &s = k.s;
    const std::string name = k.c.refs[0];
    const double value = k.c.value / DIVISOR;
    out = [&s, name, value](const R &x, R &r) { r.push_back(circle_of(s, x, name).radius - value); };
    return true;
}

/* angle, parallel, perpendicular: two lines */
template <int WHICH>
bool two_lines(const Context &k, Residuals &out) {
    if (!is_line(k, 0) || !is_line(k, 1)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    const double value = radians(k.c.value);
    out = [&s, a, b, value](const R &x, R &r) {
        const P2 u = line_of(s, x, a).u, v = line_of(s, x, b).u;
        if (WHICH == 1) r.push_back(cross2(u, v));
        else if (WHICH == 2) r.push_back(dot2(u, v));
        else r.push_back(std::remainder(std::atan2(cross2(u, v), dot2(u, v)) - value, TAU));
    };
    return true;
}

bool equal(const Context &k, Residuals &out) {
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    if (is_line(k, 0) && is_line(k, 1)) {
        out = [&s, a, b](const R &x, R &r) {
            const Line l = line_of(s, x, a), m = line_of(s, x, b);
            r.push_back(length2(l.b - l.a) - length2(m.b - m.a));
        };
        return true;
    }
    if (!is_circle(k, 0) || !is_circle(k, 1)) return false;
    out = [&s, a, b](const R &x, R &r) { r.push_back(circle_of(s, x, a).radius - circle_of(s, x, b).radius); };
    return true;
}

bool coincident(const Context &k, Residuals &out) {
    if (!is_point(k, 0) || !is_point(k, 1)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    out = [&s, a, b](const R &x, R &r) {
        const P2 d = s.point(x, b) - s.point(x, a);
        r.push_back(d.x);
        r.push_back(d.y);
    };
    return true;
}

bool concentric(const Context &k, Residuals &out) {
    if (!is_circle(k, 0) || !is_circle(k, 1)) return false;
    Constraint centres{ "coincident", { k.s.circles.at(k.c.refs[0]).centre, k.s.circles.at(k.c.refs[1]).centre } };
    return coincident({ k.s, centres }, out);
}

bool on(const Context &k, Residuals &out) {
    if (!is_point(k, 0)) return false;
    const Constrained &s = k.s;
    const std::string p = k.c.refs[0], other = k.c.refs[1];
    if (is_line(k, 1))
        out = [&s, p, other](const R &x, R &r) { r.push_back(offside(line_of(s, x, other), s.point(x, p))); };
    else if (is_circle(k, 1))
        out = [&s, p, other](const R &x, R &r) {
            const Circle c = circle_of(s, x, other);
            r.push_back(length2(s.point(x, p) - c.centre) - c.radius);
        };
    else return false;
    return true;
}

bool midpoint(const Context &k, Residuals &out) {
    if (!is_point(k, 0) || !is_line(k, 1)) return false;
    const Constrained &s = k.s;
    const std::string p = k.c.refs[0], name = k.c.refs[1];
    out = [&s, p, name](const R &x, R &r) {
        const Line l = line_of(s, x, name);
        const P2 d = s.point(x, p) - (l.a + l.b) * 0.5;
        r.push_back(d.x);
        r.push_back(d.y);
    };
    return true;
}

/* Touching keeps what was drawn: the side of a line, inside or outside a circle. */
bool tangent(const Context &k, Residuals &out) {
    if (!is_circle(k, 1)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1];
    if (is_line(k, 0)) {
        const double drawn = side(offside(line_of(s, s.guess, a), circle_of(s, s.guess, b).centre));
        out = [&s, a, b, drawn](const R &x, R &r) {
            const Circle c = circle_of(s, x, b);
            r.push_back(drawn * offside(line_of(s, x, a), c.centre) - c.radius);
        };
        return true;
    }
    if (!is_circle(k, 0)) return false;
    const Circle first = circle_of(s, s.guess, a), second = circle_of(s, s.guess, b);
    const bool within = length2(first.centre - second.centre) < std::max(first.radius, second.radius);
    const double order = side(first.radius - second.radius);
    out = [&s, a, b, within, order](const R &x, R &r) {
        const Circle p = circle_of(s, x, a), q = circle_of(s, x, b);
        const double wanted = within ? order * (p.radius - q.radius) : p.radius + q.radius;
        r.push_back(length2(p.centre - q.centre) - wanted);
    };
    return true;
}

bool symmetric(const Context &k, Residuals &out) {
    if (!is_point(k, 0) || !is_point(k, 1) || !is_line(k, 2)) return false;
    const Constrained &s = k.s;
    const std::string a = k.c.refs[0], b = k.c.refs[1], name = k.c.refs[2];
    out = [&s, a, b, name](const R &x, R &r) {
        const Line l = line_of(s, x, name);
        const P2 p = s.point(x, a), q = s.point(x, b);
        r.push_back(offside(l, (p + q) * 0.5));
        r.push_back(dot2(l.u, q - p));
    };
    return true;
}

struct Kind {
    const char *name;
    int refs;
    bool has_value;
    bool (*make)(const Context &, Residuals &);
};

const Kind KINDS[] = {
    { "fix", 1, false, fix },
    { "horizontal", 1, false, one_line<0> },
    { "vertical", 1, false, one_line<1> },
    { "length", 1, true, one_line<2> },
    { "distance", 2, true, distance },
    { "dx", 2, true, along_axis<0> },
    { "dy", 2, true, along_axis<1> },
    { "radius", 1, true, radius<1> },
    { "diameter", 1, true, radius<2> },
    { "angle", 2, true, two_lines<0> },
    { "parallel", 2, false, two_lines<1> },
    { "perpendicular", 2, false, two_lines<2> },
    { "equal", 2, false, equal },
    { "coincident", 2, false, coincident },
    { "concentric", 2, false, concentric },
    { "on", 2, false, on },
    { "midpoint", 2, false, midpoint },
    { "tangent", 2, false, tangent },
    { "symmetric", 3, false, symmetric },
};

const Kind *find(const std::string &name) {
    for (const Kind &k : KINDS)
        if (name == k.name) return &k;
    return nullptr;
}

}  // namespace

bool signature(const std::string &kind, int *refs, bool *has_value) {
    const Kind *k = find(kind);
    if (!k) return false;
    *refs = k->refs;
    *has_value = k->has_value;
    return true;
}

bool equations(const Constrained &sketch, const Constraint &constraint, Residuals &out, std::string *error) {
    const Kind *k = find(constraint.kind);
    if (k && (int)constraint.refs.size() == k->refs && k->make({ sketch, constraint }, out)) return true;
    *error = "\"" + constraint.kind + "\" cannot be applied to these";
    return false;
}

}  // namespace daicad

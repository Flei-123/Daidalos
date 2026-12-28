#include "mask.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kStrokeSteps = 8;      /* pieces of a smooth line between two of its points */

double &along(V3 &v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

double distance_to_piece(V3 p, V3 a, V3 b) {
    const V3 ab = sub(b, a), ap = sub(p, a);
    const double l2 = dot(ab, ab), t = l2 > 0 ? std::max(0.0, std::min(1.0, dot(ap, ab) / l2)) : 0;
    return length(sub(ap, mul(ab, t)));
}

double distance_to_strokes(const Strokes &s, V3 p, double reach) {
    double best = reach;
    for (const Strokes::Line &line : s.lines) {
        if (p.x < line.lo.x - best || p.x > line.hi.x + best || p.y < line.lo.y - best || p.y > line.hi.y + best ||
            p.z < line.lo.z - best || p.z > line.hi.z + best)
            continue;
        for (size_t i = 0; i + 1 < line.points.size(); ++i)
            best = std::min(best, distance_to_piece(p, line.points[i], line.points[i + 1]));
    }
    return best;
}

double stroke_weight(const Strokes &s, V3 p, V3 normal) {
    if (s.mirror) p.x = std::fabs(p.x);
    double w = 1;
    if (s.axis >= 0) {
        along(p, s.axis) = 0;
        /* seen edge-on a drawn line would smear over the whole flank */
        w = smoothstep(0.25, 0.5, std::fabs(along(normal, s.axis)));
        if (w <= 0) return 0;
    }
    const double half = s.width * 0.5, reach = half + s.soft;
    return w * (1 - smoothstep(half, reach, distance_to_strokes(s, p, reach)));
}

double within_weight(const Mask &m, V3 p) {
    const V3 middle = lerp(m.box_lo, m.box_hi, 0.5), half = mul(sub(m.box_hi, m.box_lo), 0.5);
    const double out = std::max(std::fabs(p.x - middle.x) - half.x,
                                std::max(std::fabs(p.y - middle.y) - half.y, std::fabs(p.z - middle.z) - half.z));
    return 1 - smoothstep(-m.box_soft * 0.5, m.box_soft * 0.5, out);
}

/* The line as short straight pieces, flattened when it is drawn along an axis. */
Strokes::Line line_of(const Path &path, int axis) {
    const int steps = path.smooth ? kStrokeSteps * int(path.points.size() - 1) : 0;
    Strokes::Line line;
    line.points = path.points;
    if (steps) line.points.clear();
    for (int i = 0; steps && i <= steps; ++i) line.points.push_back(path.position(double(i) / steps));
    line.lo = v3(1e30, 1e30, 1e30);
    line.hi = v3(-1e30, -1e30, -1e30);
    for (V3 &p : line.points) {
        if (axis >= 0) along(p, axis) = 0;
        line.lo = v3(std::min(line.lo.x, p.x), std::min(line.lo.y, p.y), std::min(line.lo.z, p.z));
        line.hi = v3(std::max(line.hi.x, p.x), std::max(line.hi.y, p.y), std::max(line.hi.z, p.z));
    }
    return line;
}

bool read_strokes(const Json &j, const Skeleton &skeleton, Strokes &s, std::string *err) {
    s.width = number(j, "width", s.width);
    s.soft = std::max(1e-5, number(j, "soft", s.width * 0.5));
    s.mirror = flag(j, "mirror", false);
    s.axis = axis_of(text(j, "axis"));
    if (j.get("axis") && s.axis < 0) return fail(err, "lines are drawn along \"axis\" x, y or z");
    const Json *paths = j.get("paths");
    if (!paths || !paths->size()) return fail(err, "\"lines\" need \"paths\"");
    for (size_t i = 0; i < paths->size(); ++i) {
        Path path;
        if (!read_path(paths->at(i), skeleton, path, err)) return false;
        path.smooth = flag(j, "smooth", false);
        s.lines.push_back(line_of(path, s.axis));
    }
    return true;
}

bool read_pieces(const Json &j, TextureCache &textures, Pieces &pieces, std::string *err) {
    pieces.texture = textures.load(text(j, "texture"), err);
    if (!pieces.texture) return false;
    pieces.projection.tile = number(j, "tile", pieces.texture->levels[0].tiling_m);
    pieces.projection.along = axis_of(text(j, "along", "y"));
    pieces.share = number(j, "share", pieces.share);
    pieces.soft = std::max(1e-5, number(j, "soft", pieces.soft));
    if (pieces.projection.tile <= 0) return fail(err, "the \"tile\" of \"pieces\" is a length in metres");
    return pieces.projection.along >= 0 || fail(err, "\"pieces\" lie \"along\" x, y or z");
}

double nearby(const Worn::Source &s, double distance) {
    if (s.reach <= 0 || distance >= s.reach) return 0;
    const double t = 1 - distance / s.reach;
    return s.amount * t * t;
}

double worn_weight(const Worn &w, V3 p, V3 normal, const Place &place) {
    const double local = 1 - (1 - nearby(w.joints, place.joint)) * (1 - nearby(w.edges, place.edge)) *
                                 (1 - nearby(w.foot, place.foot)) * (1 - w.everywhere);
    const double run = w.runs > 0 ? w.runs * place.form->run(w.style, p, normal) : 0;
    return 1 - (1 - std::min(1.0, local * w.luck.at(p))) * (1 - run);
}

double pieces_weight(const Pieces &pieces, double gone, V3 p, V3 normal, double texel) {
    const double order = sample(*pieces.texture, pieces.projection, p, normal, texel).color.x;
    return smoothstep(order, order + 2 * pieces.soft, gone * pieces.share);
}

bool read_source(const Json &j, const char *key, Worn::Source &s, std::string *err) {
    if (!j.get(key)) return true;
    range(j, key, &s.reach, &s.amount);
    if (s.reach > 0 && s.reach <= (std::strcmp(key, "foot") ? Form::kReach : kFar) && s.amount >= 0 && s.amount <= 1) return true;
    return fail(err, std::string("worn \"") + key + "\" is [metres, 0..1], joints and edges reach " + std::to_string(Form::kReach) + " m at most");
}

bool read_worn(const Json &j, Worn &w, std::string *err) {
    w.on = true;
    if (!read_source(j, "joints", w.joints, err) || !read_source(j, "edges", w.edges, err) || !read_source(j, "foot", w.foot, err)) return false;
    w.everywhere = number(j, "everywhere", w.everywhere);
    w.luck.uneven = number(j, "uneven", w.luck.uneven);
    w.luck.patch = number(j, "patch", w.luck.patch);
    w.luck.seed = w.style.seed = static_cast<uint32_t>(integer(j, "seed", 1));
    w.style.luck = w.luck;
    if (const Json *runs = j.get("runs")) {
        w.runs = number(*runs, "amount", 1);
        w.style.length = number(*runs, "length", w.style.length);
        w.style.width = number(*runs, "width", w.style.width);
        w.style.spacing = number(*runs, "spacing", w.style.spacing);
        w.style.wander = number(*runs, "wander", w.style.wander);
        if (w.style.length <= 0 || w.style.width <= 0 || w.style.spacing < 0.005)
            return fail(err, "worn \"runs\" have a \"length\" and \"width\" in metres, and a \"spacing\" of 0.005 at least");
    }
    return w.luck.patch > 0 || fail(err, "the \"patch\" of \"worn\" is a length in metres");
}

} // namespace

int axis_of(const std::string &name) { return name == "x" ? 0 : name == "y" ? 1 : name == "z" ? 2 : -1; }

double mask_weight(const Mask &m, V3 p, V3 normal, double texel, const Place *place) {
    double w = 1;
    double wobble = 0;
    if (m.noise) wobble = fbm(mul(p, 1.0 / m.noise_scale), 4, m.seed + 977u);
    if (m.up) w *= smoothstep(m.up_lo, m.up_hi, normal.y + wobble * 0.8);
    else if (m.noise) w *= smoothstep(m.noise_lo, m.noise_hi, 0.5 + wobble);
    if (m.height) w *= smoothstep(m.y_lo, m.y_hi, p.y + wobble * (m.y_hi - m.y_lo));
    if (m.within) w *= within_weight(m, p);
    if (w > 0 && !m.strokes.lines.empty()) w *= stroke_weight(m.strokes, p, normal);
    if (m.worn.on) w *= place ? worn_weight(m.worn, p, normal, *place) : 0;
    if (w > 0 && m.pieces.texture) w = pieces_weight(m.pieces, w, p, normal, texel);
    return w;
}

bool read_mask(const Json *j, const Skeleton &skeleton, TextureCache &textures, Mask &m, std::string *err) {
    if (!j) return true;
    if (j->get("up")) { m.up = true; range(*j, "up", &m.up_lo, &m.up_hi); }
    if (j->get("height")) { m.height = true; range(*j, "height", &m.y_lo, &m.y_hi); }
    if (j->get("noise_scale")) { m.noise = true; m.noise_scale = number(*j, "noise_scale", 1); }
    range(*j, "noise", &m.noise_lo, &m.noise_hi);
    if (j->get("noise")) m.noise = true;
    m.seed = static_cast<uint32_t>(integer(*j, "seed", 1));
    if (const Json *box = j->get("within")) {
        if (box->size() != 2) return fail(err, "\"within\" is [[x,y,z], [x,y,z]], two corners of a box");
        m.within = true;
        m.box_lo = vector3(box->at(0), m.box_lo);
        m.box_hi = vector3(box->at(1), m.box_hi);
        m.box_soft = std::max(1e-5, number(*j, "soft", 0));
    }
    const Json *worn = j->get("worn");
    if (worn && !read_worn(*worn, m.worn, err)) return false;
    const Json *pieces = j->get("pieces");
    if (pieces && !read_pieces(*pieces, textures, m.pieces, err)) return false;
    const Json *lines = j->get("lines");
    return !lines || read_strokes(*lines, skeleton, m.strokes, err);
}

} // namespace daimodel

// The people of examples/people walk, run, sit, kneel, climb and crouch: no point of a
// piece of clothing may come out of the piece that is worn over it. Measured along the
// line from the bone to the point: where it crosses the outer piece, the inner one sticks
// out by what is left of the line. Needs the kit's downloads; without them it says so.

#include "human/figure.hpp"
#include "modelling/bvh.hpp"
#include "modelling/clips.hpp"
#include "modelling/recipe_like.hpp"
#include "dai_parallel.hpp"
#include "rhi_vulkan_dual.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const double ALLOWED_CM = 0.1;
/* A skirt hangs on both legs and is open below. One point of the trousers, inside of the
 * thigh, comes out of it when a single leg goes up; only simulated cloth would yield. */
const double UNDER_A_SKIRT_CM = 6.5;
const struct Wearer { const char *name; double allowed_cm; } PEOPLE[] = {
    { "worker", ALLOWED_CM }, { "nurse", ALLOWED_CM }, { "granny", ALLOWED_CM }, { "student", ALLOWED_CM }, { "boss", ALLOWED_CM },
    { "soldier", ALLOWED_CM }, { "diver", ALLOWED_CM }, { "ghoul", ALLOWED_CM }, { "faun", UNDER_A_SKIRT_CM },
};
const char *const MOTIONS = R"([{"name":"walk","motion":"walk"}, {"name":"run","motion":"sprint"}, {"name":"sit","motion":"sit_talking"},
    {"name":"kneel","motion":"fix_kneeling"}, {"name":"climb","motion":"climb_up_ledge"}, {"name":"crouch","motion":"crouch_idle"},
    {"name":"sneak","motion":"crouch_walk_game"}])";
const int FRAMES = 6;                      /* per motion */
const double REACH = 0.1;                  /* metres; what stands further off is not worn under it */

using Matrix = std::array<float, 16>;      /* column major */

Matrix times(const Matrix &a, const Matrix &b) {
    Matrix out{};
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            for (int k = 0; k < 4; ++k) out[size_t(c * 4 + r)] += a[size_t(k * 4 + r)] * b[size_t(c * 4 + k)];
    return out;
}

Matrix turn_and_move(const float *q, V3 move) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    return { { 1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
               2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
               2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
               float(move.x), float(move.y), float(move.z), 1 } };
}

V3 moved(const Matrix &m, V3 p) {
    return v3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
              m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
}

/* The nearest key is exact enough: only what a real pose does to cloth matters. */
const float *key_at(const Track &t, double time) {
    size_t best = 0;
    for (size_t i = 0; i < t.times.size(); ++i) if (std::fabs(t.times[i] - time) < std::fabs(t.times[best] - time)) best = i;
    return &t.values[best * (t.rotation ? 4 : 3)];
}

/* What moves each joint's rest pose into the pose of the clip; no clip = the rest pose. */
std::vector<Matrix> pose(const Skeleton &s, const Clip *clip, double time) {
    std::vector<Matrix> world, skin;
    for (size_t j = 0; j < s.joints.size(); ++j) {
        const Joint &joint = s.joints[j];
        float turn[4] = { 0, 0, 0, 1 };
        V3 at = joint.parent < 0 ? joint.pos : sub(joint.pos, s.joints[size_t(joint.parent)].pos);
        if (clip)
            for (const Track &t : clip->tracks) {
                if (t.joint != int(j)) continue;
                const float *v = key_at(t, time);
                if (t.rotation) std::copy(v, v + 4, turn);
                else at = v3(v[0], v[1], v[2]);
            }
        const Matrix local = turn_and_move(turn, at);
        world.push_back(joint.parent < 0 ? local : times(world[size_t(joint.parent)], local));
        const float still[4] = { 0, 0, 0, 1 };
        skin.push_back(times(world.back(), turn_and_move(still, mul(joint.pos, -1))));
    }
    return skin;
}

TriMesh posed(const TriMesh &mesh, const std::vector<Matrix> &skin) {
    TriMesh out;
    out.idx = mesh.idx;
    out.pos.resize(mesh.pos.size());
    daipar::for_rows(int(mesh.pos.size()), [&](int i) {
        const Weights &w = mesh.skin[size_t(i)];
        const V3 &p = mesh.pos[size_t(i)];
        dairays::DualQuat sum;
        for (size_t k = 0; k < 4; ++k) if (w.weight[k] > 0) sum.mix_in(skin[w.joint[k]].data(), w.weight[k]);
        const dai_vec3 to = sum.moved({ float(p.x), float(p.y), float(p.z) });
        out.pos[size_t(i)] = v3(to.x, to.y, to.z);
    }, 256);
    return out;
}

V3 nearest_between(V3 a, V3 b, V3 p) {
    const V3 ab = sub(b, a);
    const double t = dot(sub(p, a), ab) / std::max(1e-12, dot(ab, ab));
    return add(a, mul(ab, std::max(0.0, std::min(1.0, t))));
}

/* The nearest point on the bones that start in joint `j`. */
V3 on_bones(const Skeleton &s, const std::vector<Matrix> &skin, size_t j, V3 p) {
    const auto at = [&](size_t k) { return moved(skin[k], s.joints[k].pos); };
    V3 best = at(j);
    for (size_t k = 0; k < s.joints.size(); ++k) {
        if (s.joints[k].parent != int(j)) continue;
        const V3 there = nearest_between(at(j), at(k), p);
        if (length(sub(p, there)) < length(sub(p, best))) best = there;
    }
    return best;
}

/* Mixed like the hold of the joints: the middle of a skirt hangs on both thighs. */
V3 on_bone(const Skeleton &s, const std::vector<Matrix> &skin, const Weights &held, V3 p) {
    V3 out = v3(0, 0, 0);
    for (size_t k = 0; k < 4; ++k) if (held.weight[k] > 0) out = add(out, mul(on_bones(s, skin, held.joint[k], p), held.weight[k]));
    return out;
}

struct Finding { double cm = 0; V3 rest; int points = 0; };

/* The place of the outer piece a point is worn under. */
struct Cover { bool any = false; Hit at; double side = 1; };

double beyond(const TriMesh &outer, const Hit &at, V3 p) {
    const uint32_t *c = &outer.idx[size_t(at.triangle) * 3];
    const V3 a = outer.pos[c[0]], ab = sub(outer.pos[c[1]], a), ac = sub(outer.pos[c[2]], a);
    const V3 there = add(a, add(mul(ab, at.u), mul(ac, at.v)));
    return dot(sub(p, there), normalise(cross(ab, ac)));
}

/* Which points of `inner` lie under `outer` or come out of it, in the rest pose. */
std::vector<Cover> worn_under(const Skeleton &s, const TriMesh &inner, const TriMesh &outer) {
    const Bvh surface(outer);
    const std::vector<Matrix> rest = pose(s, nullptr, 0);
    std::vector<Cover> out(inner.pos.size());
    daipar::for_rows(int(out.size()), [&](int i) {
        const V3 &p = inner.pos[size_t(i)], from = on_bone(s, rest, inner.skin[size_t(i)], p), way = sub(p, from);
        const double far = length(way);
        Cover &c = out[size_t(i)];
        c.any = far > 1e-6 && surface.ray(from, mul(way, 1 / far), far + REACH, &c.at);
        if (c.any) c.side = (beyond(outer, c.at, p) > 0) == (c.at.t < far) ? 1 : -1;      /* linings face inward */
    }, 64);
    return out;
}

/* Counts what is beyond the outer piece both on the line from the bone and at the place
 * it was worn under: in a deep crouch cloth folds over itself, which is no fault. */
Finding sticks_out(const Skeleton &s, const std::vector<Matrix> &skin, const TriMesh &inner, const TriMesh &inner_now, const std::vector<Cover> &under, const Bvh &outer) {
    std::vector<double> out(inner.pos.size(), 0);
    daipar::for_rows(int(out.size()), [&](int i) {
        const Cover &c = under[size_t(i)];
        if (!c.any) return;
        const V3 p = inner_now.pos[size_t(i)], from = on_bone(s, skin, inner.skin[size_t(i)], p), way = sub(p, from);
        const double far = length(way);
        Hit hit;
        if (far > 1e-6 && outer.ray(from, mul(way, 1 / far), far, &hit))
            out[size_t(i)] = 100 * std::max(0.0, std::min(far - hit.t, c.side * beyond(outer.mesh(), c.at, p)));
    }, 64);
    Finding f;
    for (size_t i = 0; i < out.size(); ++i) {
        f.points += out[i] > ALLOWED_CM;
        if (out[i] > f.cm) { f.cm = out[i]; f.rest = inner.pos[i]; }
    }
    return f;
}

bool read_figure(const std::string &name, daihuman::Figure *out, std::string *err) {
    const std::string folder = "examples/people";
    std::ifstream in(folder + "/" + name + ".json", std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    daijson::Document doc;
    if (!doc.parse(content.c_str(), content.size(), err)) return false;
    const Json *root = doc.root();
    RecipeSources keep;
    return complete_recipe(&root, folder, keep, err) && daihuman::make_figure(*root->get("human"), *out, err);
}

/* Clothes come out of the kit from the outside in. */
void check_pose(const Wearer &who, const daihuman::Figure &f, const Clip *clip, double time, double *worst) {
    const std::vector<Matrix> skin = pose(f.skeleton, clip, time);
    std::vector<const daihuman::FigurePart *> clothes;
    for (const auto &p : f.parts) if (p.material.nature == Nature::CLOTH) clothes.push_back(&p);
    std::vector<TriMesh> now;
    for (const auto *p : clothes) now.push_back(posed(p->mesh, skin));
    for (size_t o = 0; o + 1 < clothes.size(); ++o) {
        const Bvh outer(now[o]);
        for (size_t i = o + 1; i < clothes.size(); ++i) {
            const Finding found = sticks_out(f.skeleton, skin, clothes[i]->mesh, now[i], worn_under(f.skeleton, clothes[i]->mesh, clothes[o]->mesh), outer);
            *worst = std::max(*worst, found.cm);
            CHECK(found.cm <= who.allowed_cm, "%s, %s at %.2f s: %s comes out of %s by %.2f cm (%d points, worst from %.2f %.2f %.2f)", who.name,
                  clip ? clip->name.c_str() : "rest", time, clothes[i]->name.c_str(), clothes[o]->name.c_str(), found.cm, found.points,
                  found.rest.x, found.rest.y, found.rest.z);
        }
    }
}

bool check_person(const Wearer &who, const Json &motions) {
    daihuman::Figure figure;
    std::string err;
    if (!read_figure(who.name, &figure, &err)) {
        const bool offline = err.find("download") != std::string::npos || err.find("fetch") != std::string::npos;
        CHECK(offline, "%s: %s", who.name, err.c_str());
        std::printf("  %s is not measured: %s\n", who.name, err.c_str());
        return !offline;
    }
    std::vector<Clip> clips;
    CHECK(read_clips(&motions, figure.skeleton, 0, clips, &err) && clips.size() == motions.size(), "%s", err.c_str());
    double worst = 0;
    check_pose(who, figure, nullptr, 0, &worst);
    for (const Clip &c : clips)
        for (int i = 0; i < FRAMES; ++i) check_pose(who, figure, &c, c.duration * i / FRAMES, &worst);
    std::printf("  %-8s at most %.2f cm\n", who.name, worst);
    return true;
}

} // namespace

int main(int argc, char **argv) {
    daijson::Document motions;
    std::string err;
    CHECK(motions.parse(MOTIONS, std::strlen(MOTIONS), &err), "%s", err.c_str());
    for (const Wearer &who : PEOPLE) {
        if (argc > 1 && std::string(argv[1]) != who.name) continue;
        if (!check_person(who, *motions.root())) break;
    }
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

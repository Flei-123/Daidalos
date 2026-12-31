#include "swing.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {
namespace {

using daimodel::Joint;
using daimodel::TriMesh;
using daimodel::V3;
using daimodel::Weights;

const double PI = 3.14159265358979;

/* A ring of chains around an axis, hanging from `top` down to the lowest point. */
struct Fall {
    const char *prefix;
    std::vector<double> angles;        /* around +y, 0 = the face's side (+z) */
    int    links;
    double most;                       /* share of a point the chains may take over */
    double soften;                     /* metres below the top until they have it */
};

struct Ring { std::vector<int> first; double top, step; };      /* first joint of every chain */

double turned(double a) { return std::remainder(a, 2 * PI); }

double smooth(double t) {
    t = std::max(0.0, std::min(1.0, t));
    return t * t * (3 - 2 * t);
}

/* Where the chains hang: at the mean distance of the points from the axis, per height. */
double radius_at(const TriMesh &mesh, const V3 &axis, double angle, double y, double band) {
    double sum = 0, count = 0;
    for (const V3 &p : mesh.pos) {
        if (std::fabs(p.y - y) > band || std::fabs(turned(std::atan2(p.x - axis.x, p.z - axis.z) - angle)) > 0.6) continue;
        sum += std::hypot(p.x - axis.x, p.z - axis.z);
        count += 1;
    }
    return count > 0 ? sum / count : -1;
}

/* `anchors`: the joint each chain hangs from, one per angle. */
Ring add_ring(daimodel::Skeleton &skeleton, const Fall &fall, const TriMesh &mesh, const V3 axis,
              const std::vector<int> &anchors, double top, double bottom) {
    Ring ring;
    ring.top = top;
    ring.step = (top - bottom) / fall.links;
    for (size_t c = 0; c < fall.angles.size(); ++c) {
        double out = 0.08;
        int parent = anchors[c];
        ring.first.push_back(int(skeleton.joints.size()));
        /* One joint more than links: the last one only marks the end of the strand. */
        for (int i = 0; i < fall.links; ++i) {
            const double y = top - ring.step * i, found = radius_at(mesh, axis, fall.angles[c], y, ring.step / 2);
            if (found > 0) out = found;
            Joint j;
            j.name = std::string(fall.prefix) + "_" + std::to_string(c) + "_" + std::to_string(i + 1);
            j.parent = parent;
            j.pos = daimodel::v3(axis.x + std::sin(fall.angles[c]) * out, y, axis.z + std::cos(fall.angles[c]) * out);
            j.radius = 0.02;
            parent = int(skeleton.joints.size());
            skeleton.joints.push_back(j);
        }
    }
    return ring;
}

struct Share { int joint; double weight; };

Weights strongest(std::vector<Share> all) {
    std::sort(all.begin(), all.end(), [](const Share &a, const Share &b) {
        return a.weight != b.weight ? a.weight > b.weight : a.joint < b.joint;
    });
    all.resize(std::min<size_t>(all.size(), 4));
    double sum = 0;
    for (const Share &s : all) sum += s.weight;
    Weights out;
    for (size_t i = 0; i < all.size() && sum > 0; ++i) {
        out.joint[i] = uint8_t(all[i].joint);
        out.weight[i] = float(all[i].weight / sum);
    }
    return out;
}

/* The two chains next to a point, and along each the two joints next to its height. */
void hang(TriMesh &mesh, const Fall &fall, const Ring &ring, const V3 &axis) {
    const size_t chains = fall.angles.size();
    for (size_t v = 0; v < mesh.pos.size() && v < mesh.skin.size(); ++v) {
        const V3 &p = mesh.pos[v];
        const double taken = fall.most * smooth((ring.top - p.y) / fall.soften);
        if (taken <= 0) continue;
        const double angle = std::atan2(p.x - axis.x, p.z - axis.z);
        size_t near = 0, next = 1;
        std::vector<double> away(chains);
        for (size_t c = 0; c < chains; ++c) away[c] = std::fabs(turned(angle - fall.angles[c]));
        for (size_t c = 1; c < chains; ++c) if (away[c] < away[near]) near = c;
        next = near == 0 ? 1 : 0;
        for (size_t c = 0; c < chains; ++c) if (c != near && away[c] < away[next]) next = c;
        if (away[near] > PI / 2) continue;                 /* the face's side of the hair */
        const double of_next = away[near] / std::max(1e-6, away[near] + away[next]);
        const double along = std::max(0.0, std::min(double(fall.links - 1), (ring.top - p.y) / ring.step - 0.5));
        const int low = std::min(fall.links - 1, int(along)), high = std::min(fall.links - 1, low + 1);
        std::vector<Share> shares;
        for (size_t k = 0; k < 4; ++k)
            if (mesh.skin[v].weight[k] > 0) shares.push_back({ mesh.skin[v].joint[k], (1 - taken) * mesh.skin[v].weight[k] });
        for (const auto &chain : { std::make_pair(near, 1 - of_next), std::make_pair(next, of_next) }) {
            shares.push_back({ ring.first[chain.first] + low, taken * chain.second * (1 - (along - low)) });
            shares.push_back({ ring.first[chain.first] + high, taken * chain.second * (along - low) });
        }
        mesh.skin[v] = strongest(shares);
    }
}

double lowest(const TriMesh &mesh) {
    double y = 1e9;
    for (const V3 &p : mesh.pos) y = std::min(y, p.y);
    return y;
}

void swing_hair(Figure &figure, TriMesh &mesh) {
    const double ABOVE_HEAD_JOINT = 0.04, SHORTEST = 0.09;
    static const Fall HAIR = { "hair", { PI, 0.75 * PI, -0.75 * PI, 0.5 * PI, -0.5 * PI }, 3, 0.9, 0.08 };
    const int head = figure.skeleton.find("head");
    if (head < 0) return;
    const double top = figure.skeleton.joints[size_t(head)].pos.y + ABOVE_HEAD_JOINT, bottom = lowest(mesh);
    if (top - bottom < SHORTEST) return;                    /* short hair stays put */
    const V3 axis = figure.skeleton.joints[size_t(head)].pos;
    const std::vector<int> anchors(HAIR.angles.size(), head);
    hang(mesh, HAIR, add_ring(figure.skeleton, HAIR, mesh, axis, anchors, top, bottom), axis);
}

/* A skirt or robe bridges the legs: at mid thigh its cloth runs across the middle
 * line, in front and behind. The legs of trousers are apart there. */
bool bridges_legs(const TriMesh &mesh, const V3 &hips, double height) {
    const double DEPTH = 0.04;
    bool front = false, back = false;
    for (size_t i = 0; i + 2 < mesh.idx.size(); i += 3)
        for (size_t k = 0; k < 3; ++k) {
            const V3 &a = mesh.pos[mesh.idx[i + k]], &b = mesh.pos[mesh.idx[i + (k + 1) % 3]];
            if ((a.x - hips.x) * (b.x - hips.x) >= 0 || (a.y - height) * (b.y - height) > 0) continue;
            front = front || a.z > hips.z + DEPTH;
            back = back || a.z < hips.z - DEPTH;
        }
    return front && back;
}

/* Every skirt-like layer shares one ring, so that layers stay over each other. The
 * chains hang from the thigh of their side: a hem has to go where the leg goes. */
void swing_hems(Figure &figure) {
    static const Fall HEM = { "cloth", { PI / 4, 3 * PI / 4, -3 * PI / 4, -PI / 4 }, 2, 0.5, 0.18 };
    const int hips = figure.skeleton.find("hips"), thigh = figure.skeleton.find("thigh_l"), knee = figure.skeleton.find("knee_l"),
              other = figure.skeleton.find("thigh_r");
    if (hips < 0 || thigh < 0 || knee < 0 || other < 0) return;
    const V3 axis = figure.skeleton.joints[size_t(hips)].pos;
    const double top = figure.skeleton.joints[size_t(thigh)].pos.y;
    const double middle = (top + figure.skeleton.joints[size_t(knee)].pos.y) / 2;
    std::vector<TriMesh *> hems;
    for (FigurePart &part : figure.parts)
        if (part.material.nature == daimodel::Nature::CLOTH && bridges_legs(part.mesh, axis, middle)) hems.push_back(&part.mesh);
    if (hems.empty()) return;
    const TriMesh *longest = hems.front();
    for (const TriMesh *m : hems) if (lowest(*m) < lowest(*longest)) longest = m;
    const bool left_is_plus = figure.skeleton.joints[size_t(thigh)].pos.x > axis.x;
    std::vector<int> anchors;
    for (const double angle : HEM.angles) anchors.push_back((std::sin(angle) > 0) == left_is_plus ? thigh : other);
    const Ring ring = add_ring(figure.skeleton, HEM, *longest, axis, anchors, top, lowest(*longest));
    for (TriMesh *m : hems) hang(*m, HEM, ring, axis);
}

}  // namespace

void add_swing_chains(Figure &figure) {
    for (FigurePart &part : figure.parts)
        if (part.name == "hair") swing_hair(figure, part.mesh);
    swing_hems(figure);
}

}  // namespace daihuman

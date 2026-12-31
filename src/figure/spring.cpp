#include "spring.hpp"

#include <cstring>

namespace daifigure {
namespace {

using daimath::conjugate;
using daimath::qmul;
using daimath::rotate;

const SpringKind KINDS[] = {
    { "tail", 14.0f, 0.1f, 0.0f, 0.9f },
    { "hair", 14.0f, 0.08f, 0.25f, 0.7f },
    { "cloth", 14.0f, 0.1f, 0.2f, 0.45f },
};
const float GRAVITY = 9.81f;
const float HIT_SHARE = 0.15f;          // thickness of a strand or hem, of its bone length
const int FIT_ROUNDS = 4;
const float TELEPORT = 3.0f;            // metres per step: a cut or a spawn, not a movement

const SpringKind *kind_of(const std::string &name) {
    for (const SpringKind &k : KINDS)
        if (name.compare(0, std::strlen(k.prefix), k.prefix) == 0) return &k;
    return nullptr;
}

int depth_of(const Skeleton &s, int node) {
    int depth = 0;
    for (; s.parents[node] >= 0; node = s.parents[node]) ++depth;
    return depth;
}

void find_chains(const Skeleton &s, SpringRig *rig) {
    const int count = (int)s.parents.size();
    std::vector<std::vector<int>> children(count);
    for (int i = 0; i < count; ++i)
        if (s.parents[i] >= 0 && kind_of(s.names[i])) children[s.parents[i]].push_back(i);
    for (int i = 0; i < count; ++i) {
        const SpringKind *kind = kind_of(s.names[i]);
        const int up = s.parents[i];
        const bool continues = up >= 0 && kind_of(s.names[up]) == kind && children[up].front() == i;
        if (!kind || continues) continue;
        Chain chain{ kind, {} };
        for (int j = i; j >= 0; j = children[j].empty() ? -1 : children[j].front()) chain.joints.push_back(j);
        rig->chains.push_back(chain);
    }
    std::stable_sort(rig->chains.begin(), rig->chains.end(), [&](const Chain &a, const Chain &b) {
        return depth_of(s, a.joints.front()) < depth_of(s, b.joints.front());
    });
}

dai_vec3 to_world(const Root &root, dai_vec3 p) { return add(root.position, rotate(root.rotation, scaled(p, root.scale))); }

struct Segment { dai_vec3 a, b; float radius; };

dai_vec3 nearest(const Segment &s, dai_vec3 p) {
    const dai_vec3 along = sub(s.b, s.a);
    const float l = dot(along, along);
    const float t = l > 1e-9f ? std::max(0.0f, std::min(1.0f, dot(sub(p, s.a), along) / l)) : 0.0f;
    return add(s.a, scaled(along, t));
}

// Only the capsules a bone swung around `head` can touch: a body has dozens.
std::vector<Segment> in_reach(const std::vector<Segment> &body, dai_vec3 head, float bone) {
    std::vector<Segment> out;
    for (const Segment &s : body)
        if (length(sub(head, nearest(s, head))) < bone * (1 + HIT_SHARE) + s.radius) out.push_back(s);
    return out;
}

// Never deeper than the animated pose itself sits: a tail root starts inside the rump.
dai_vec3 pushed_out(const std::vector<Segment> &body, dai_vec3 p, dai_vec3 authored, float hit) {
    for (const Segment &s : body) {
        const float keep = std::min(s.radius + hit, length(sub(authored, nearest(s, authored))));
        const dai_vec3 core = nearest(s, p);
        if (length(sub(p, core)) < keep) p = add(core, scaled(unit(sub(p, core), sub(authored, core)), keep));
    }
    return p;
}

dai_vec3 within(dai_vec3 direction, dai_vec3 rest, float limit) {
    const float angle = std::acos(std::max(-1.0f, std::min(1.0f, dot(direction, rest))));
    if (angle <= limit) return direction;
    const dai_vec3 side = unit(sub(direction, scaled(rest, dot(direction, rest))), { 1, 0, 0 });
    return add(scaled(rest, std::cos(limit)), scaled(side, std::sin(limit)));
}

// The end of a joint's bone in its own frame; the last one goes on as far as it came.
dai_vec3 bone_of(const Chain &chain, size_t at, const Pose &pose) {
    if (at + 1 < chain.joints.size()) return pose.position(chain.joints[at + 1]);
    const int node = chain.joints[at];
    return rotate(conjugate(pose.rotation(node)), pose.position(node));
}

// Where the animated pose alone puts that end, whatever the joints above swung.
dai_vec3 posed_tail(const Skeleton &s, const Root &root, const Chain &chain, size_t at, const Pose &pose) {
    const Placed p = placed(s, pose, chain.joints[at]);
    return to_world(root, add(p.position, rotate(p.rotation, bone_of(chain, at, pose))));
}

struct Stepping {
    const Skeleton &skeleton;
    const Root &root;
    const std::vector<Segment> &body;
    const Pose &animated;
    float dt;
    bool restart;
};

void step_joint(const Stepping &s, const Chain &chain, size_t at, size_t slot, Pose *pose, SpringState *state) {
    const int node = chain.joints[at];
    const Placed placed_at = placed(s.skeleton, *pose, node);
    const dai_vec3 head = to_world(s.root, placed_at.position);
    const dai_quat facing = qmul(s.root.rotation, placed_at.rotation);
    const dai_vec3 reach = scaled(rotate(facing, bone_of(chain, at, *pose)), s.root.scale);
    const float bone = length(reach);
    if (bone < 1e-5f) return;
    const dai_vec3 rest = scaled(reach, 1 / bone), authored = add(head, reach);
    dai_vec3 &tail = state->tail[slot], &before = state->before[slot];
    if (s.restart) tail = before = authored;
    const SpringKind &k = *chain.kind;
    const float pull = k.frequency * s.dt * k.frequency * s.dt;
    dai_vec3 next = add(tail, scaled(sub(tail, before), 1 - k.drag));
    next = add(next, scaled(sub(authored, tail), pull));
    next.y -= GRAVITY * k.gravity * s.dt * s.dt;
    const dai_vec3 posed = posed_tail(s.skeleton, s.root, chain, at, s.animated);
    dai_vec3 aimed = within(unit(sub(next, head), rest), rest, k.limit);
    const std::vector<Segment> near = in_reach(s.body, head, bone);
    // Keeping the bone's length can lead back into a capsule, so push and fit in turns.
    for (int round = 0; round < FIT_ROUNDS; ++round)
        aimed = unit(sub(pushed_out(near, add(head, scaled(aimed, bone)), posed, bone * HIT_SHARE), head), rest);
    before = tail;
    tail = add(head, scaled(aimed, bone));
    const dai_quat swung = qmul(turn_from_to(rest, aimed), facing);
    const dai_quat turn = qmul(conjugate(facing), swung);
    state->turn[slot] = turn;
    pose->set_rotation(node, qmul(pose->rotation(node), turn));
}

std::vector<Segment> segments(const SpringRig &rig, const Skeleton &s, const Pose &pose, const Root &root) {
    std::vector<Segment> out;
    for (const Capsule &c : rig.capsules)
        out.push_back({ to_world(root, placed(s, pose, c.from).position), to_world(root, placed(s, pose, c.to).position),
                        c.radius * root.scale });
    return out;
}

}  // namespace

SpringRig spring_rig(const Skeleton &s, const std::function<float(int)> &radius_of) {
    SpringRig rig;
    find_chains(s, &rig);
    if (rig.empty()) return rig;
    for (int i = 0; i < (int)s.parents.size(); ++i) {
        const int up = s.parents[i];
        if (up < 0 || kind_of(s.names[i]) || kind_of(s.names[up])) continue;
        const float radius = radius_of(up);
        if (radius > 0) rig.capsules.push_back({ up, i, radius });
    }
    return rig;
}

void spring_step(const SpringRig &rig, const Skeleton &s, const Pose &animated, const Root &root, float dt,
                 SpringState *state) {
    size_t count = 0;
    for (const Chain &c : rig.chains) count += c.joints.size();
    const bool restart = state->tail.size() != count || length(sub(root.position, state->root)) > TELEPORT;
    if (restart) {
        state->tail.assign(count, dai_vec3{ 0, 0, 0 });
        state->before = state->tail;
        state->turn.assign(count, dai_quat{ 0, 0, 0, 1 });
    }
    state->root = root.position;
    const std::vector<Segment> body = segments(rig, s, animated, root);
    const Stepping stepping{ s, root, body, animated, dt, restart };
    Pose pose = animated;
    size_t slot = 0;
    for (const Chain &chain : rig.chains)
        for (size_t at = 0; at < chain.joints.size(); ++at) step_joint(stepping, chain, at, slot++, &pose, state);
}

void spring_apply(const SpringRig &rig, const SpringState &state, Pose *pose) {
    size_t slot = 0;
    for (const Chain &chain : rig.chains)
        for (const int node : chain.joints) {
            if (slot >= state.turn.size()) return;
            pose->set_rotation(node, qmul(pose->rotation(node), state.turn[slot++]));
        }
}

void spring_push(SpringState *state, dai_vec3 velocity, float dt) {
    for (dai_vec3 &before : state->before) before = sub(before, scaled(velocity, dt));
}

}  // namespace daifigure

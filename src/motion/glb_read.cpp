#include "glb.hpp"

#include "../dai_gltf_common.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const size_t kMaxFrames = 36000;

struct Local { float t[3] = { 0, 0, 0 }, r[4] = { 0, 0, 0, 1 }, s[3] = { 1, 1, 1 }; };

struct Curve { int node; char path; std::vector<float> times, values; int stride; bool step; };

void read_floats(const Value *a, float *out, int n) {
    for (int i = 0; a && i < n && a->at(i); ++i) out[i] = static_cast<float>(a->at(i)->num());
}

/* The value of a curve at a time, linear between keys. */
void evaluate(const Curve &c, double time, float *out, int n) {
    size_t i = std::upper_bound(c.times.begin(), c.times.end(), static_cast<float>(time)) - c.times.begin();
    const size_t a = i ? i - 1 : 0, b = std::min(i, c.times.size() - 1);
    const double span = c.times[b] - c.times[a];
    const double u = c.step || span <= 0 ? 0 : std::max(0.0, std::min(1.0, (time - c.times[a]) / span));
    /* Cubic splines store in-tangent, value, out-tangent: take the values. */
    const float *va = &c.values[(a * c.stride + c.stride / 2) * n], *vb = &c.values[(b * c.stride + c.stride / 2) * n];
    double sign = 1, along = 0;
    for (int k = 0; k < n; ++k) along += va[k] * vb[k];
    if (n == 4 && along < 0) sign = -1;
    for (int k = 0; k < n; ++k) out[k] = static_cast<float>(va[k] + (sign * vb[k] - va[k]) * u);
}

} // namespace

struct Glb::State {
    mutable Loader ld;
    std::vector<uint8_t> bytes;
    std::vector<int> parent, order;   /* order: parents before children */
    std::vector<Local> rest;

    const Value *nodes() const { return ld.root->get("nodes"); }

    void add_in_order(int node, int depth, std::vector<bool> &seen) {
        if (node < 0 || node >= static_cast<int>(seen.size()) || seen[node] || depth > 256) return;
        seen[node] = true;
        order.push_back(node);
        const Value *children = nodes()->at(node)->get("children");
        for (size_t i = 0; children && i < children->size(); ++i)
            add_in_order(children->at(i)->integer(), depth + 1, seen);
    }

    void read_nodes() {
        const size_t count = nodes() ? nodes()->size() : 0;
        parent.assign(count, -1);
        rest.assign(count, Local());
        for (size_t i = 0; i < count; ++i) {
            const Value &n = *nodes()->at(i);
            read_floats(n.get("translation"), rest[i].t, 3);
            read_floats(n.get("rotation"), rest[i].r, 4);
            read_floats(n.get("scale"), rest[i].s, 3);
            if (const Value *m = n.get("matrix")) {
                M4 matrix = m4_identity();
                read_floats(m, matrix.m, 16);
                dai_vec3 t, s;
                dai_quat q;
                m4_decompose(matrix, &t, &q, &s);
                rest[i] = { { t.x, t.y, t.z }, { q.x, q.y, q.z, q.w }, { s.x, s.y, s.z } };
            }
            const Value *children = n.get("children");
            for (size_t c = 0; children && c < children->size(); ++c) {
                const int child = children->at(c)->integer();
                if (child >= 0 && child < static_cast<int>(count)) parent[child] = static_cast<int>(i);
            }
        }
        std::vector<bool> seen(count, false);
        for (size_t i = 0; i < count; ++i)
            if (parent[i] < 0) add_in_order(static_cast<int>(i), 0, seen);
    }

    /* World position and rotation of every node, scale applied to positions. */
    void world(const std::vector<Local> &locals, std::vector<V3> &pos, std::vector<Quat> &rot,
               std::vector<double> *unit = nullptr) const {
        std::vector<M4> matrix(locals.size(), m4_identity());
        if (unit) unit->assign(locals.size(), 1);
        pos.assign(locals.size(), v3(0, 0, 0));
        rot.assign(locals.size(), Quat{});
        for (int node : order) {
            const Local &l = locals[node];
            const M4 own = m4_trs(l.t, l.r, l.s);
            if (unit && parent[node] >= 0) {
                const float *m = matrix[parent[node]].m;
                (*unit)[node] = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
            }
            matrix[node] = parent[node] >= 0 ? m4_mul(matrix[parent[node]], own) : own;
            pos[node] = v3(matrix[node].m[12], matrix[node].m[13], matrix[node].m[14]);
            const Quat q = { l.r[0], l.r[1], l.r[2], l.r[3] };
            rot[node] = normalised(parent[node] >= 0 ? rot[parent[node]] * q : q);
        }
    }

    bool read_curves(const Value &anim, std::vector<Curve> &out) const {
        const Value *channels = anim.get("channels"), *samplers = anim.get("samplers");
        for (size_t i = 0; channels && samplers && i < channels->size(); ++i) {
            const Value *target = channels->at(i)->get("target");
            const Value *sampler = samplers->at(channels->at(i)->int_at("sampler", -1));
            if (!target || !sampler) continue;
            const std::string path = target->str_at("path", ""), mode = sampler->str_at("interpolation", "LINEAR");
            if (path != "translation" && path != "rotation" && path != "scale") continue;
            Curve c{ target->int_at("node", -1), path[0], {}, {}, mode == "CUBICSPLINE" ? 3 : 1, mode == "STEP" };
            const int width = c.path == 'r' ? 4 : 3;
            if (!ld.read_accessor_float(sampler->int_at("input", -1), 1, c.times, nullptr) ||
                !ld.read_accessor_float(sampler->int_at("output", -1), width, c.values, nullptr))
                return false;
            if (c.node < 0 || c.node >= static_cast<int>(rest.size()) || c.times.empty() ||
                c.values.size() < c.times.size() * c.stride * width)
                continue;
            out.push_back(std::move(c));
        }
        return true;
    }
};

Glb::Glb() : state_(new State()) {}
Glb::~Glb() {}

bool Glb::open(const std::string &path, std::string *err) {
    State &s = *state_;
    const auto bad = [&](const std::string &why) { *err = path + ": " + why; return false; };
    if (!read_file(path, s.bytes)) return bad("cannot read it");
    if (s.bytes.size() < 20 || std::memcmp(s.bytes.data(), "glTF", 4)) return bad("not a .glb");
    const char *json = nullptr;
    size_t json_size = 0;
    for (size_t at = 12; at + 8 <= s.bytes.size();) {
        uint32_t size = 0, type = 0;
        std::memcpy(&size, &s.bytes[at], 4);
        std::memcpy(&type, &s.bytes[at + 4], 4);
        if (size > s.bytes.size() - at - 8) return bad("truncated");
        const uint8_t *payload = s.bytes.data() + at + 8;
        if (type == 0x4E4F534A) { json = reinterpret_cast<const char *>(payload); json_size = size; }
        if (type == 0x004E4942) s.ld.buffers.assign(1, std::vector<uint8_t>(payload, payload + size));
        at += 8 + size;
    }
    std::string error;
    if (!json || !s.ld.doc.parse(json, json_size, &error)) return bad("unreadable JSON " + error);
    s.ld.root = s.ld.doc.root();
    s.read_nodes();
    return true;
}

void Glb::tree(Rig &out, std::vector<int> *gltf_node) const {
    const State &s = *state_;
    std::vector<bool> wanted(s.parent.size(), true);
    const Value *skins = s.ld.root->get("skins");
    if (skins && skins->size()) {
        wanted.assign(s.parent.size(), false);
        for (size_t k = 0; k < skins->size(); ++k) {
            const Value *joints = skins->at(k)->get("joints");
            for (size_t i = 0; joints && i < joints->size(); ++i)
                for (int n = joints->at(i)->integer(); n >= 0 && n < static_cast<int>(wanted.size()) && !wanted[n];
                     n = s.parent[n])
                    wanted[n] = true;
        }
    }
    std::vector<V3> pos;
    std::vector<Quat> rot;
    std::vector<double> unit;
    s.world(s.rest, pos, rot, &unit);
    std::vector<int> mine(s.parent.size(), -1), files;
    out.nodes.clear();
    for (int n : s.order) {
        if (!wanted[n]) continue;
        mine[n] = static_cast<int>(out.nodes.size());
        files.push_back(n);
        const int up = s.parent[n] >= 0 ? mine[s.parent[n]] : -1;
        out.nodes.push_back({ s.nodes()->at(n)->str_at("name", ""), up, pos[n], rot[n], 0, unit[n] });
    }
    if (gltf_node) *gltf_node = files;
}

bool Glb::rig(Rig &out, std::vector<int> *gltf_node, std::string *err) const {
    tree(out, gltf_node);
    return finish_rig(out, err);
}

std::vector<std::string> Glb::animation_names() const {
    std::vector<std::string> names;
    const Value *list = state_->ld.root->get("animations");
    for (size_t i = 0; list && i < list->size(); ++i)
        names.push_back(list->at(i)->str_at("name", ("clip" + std::to_string(i)).c_str()));
    return names;
}

bool Glb::sample(size_t animation, const Rig &rig, const std::vector<int> &gltf_node, std::vector<Pose> &out,
                 std::string *err) const {
    const State &s = *state_;
    std::vector<Curve> curves;
    if (!s.read_curves(*s.ld.root->get("animations")->at(animation), curves)) {
        *err = "unreadable animation data";
        return false;
    }
    double end = 0;
    for (const Curve &c : curves) end = std::max(end, static_cast<double>(c.times.back()));
    const size_t count = std::min(kMaxFrames, static_cast<size_t>(std::floor(end * kFps + 0.5)) + 1);
    std::vector<V3> pos;
    std::vector<Quat> rot;
    for (size_t f = 0; f < count; ++f) {
        std::vector<Local> locals = s.rest;
        for (const Curve &c : curves) {
            float *into = c.path == 't' ? locals[c.node].t : c.path == 'r' ? locals[c.node].r : locals[c.node].s;
            evaluate(c, f / kFps, into, c.path == 'r' ? 4 : 3);
        }
        s.world(locals, pos, rot);
        Pose pose;
        for (size_t i = 0; i < rig.nodes.size(); ++i) {
            pose.pos.push_back(pos[gltf_node[i]]);
            pose.rot.push_back(rot[gltf_node[i]]);
        }
        out.push_back(pose);
    }
    return true;
}

} // namespace daimotion

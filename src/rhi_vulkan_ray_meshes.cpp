#include "rhi_vulkan_dual.hpp"
#include "rhi_vulkan_rays.hpp"

#include <algorithm>

namespace dairays {

namespace {

const uint32_t LEAF_TRIANGLES = 3;
const size_t   WORTH_CLEANING = 200000;     // abandoned triangles, about 15 MB
const uint32_t KEPT_FRAMES = 2;             // for shapes that change all the time

// As posed_vertex() in shaders/include/figure.glsl.
void pose(const dai_renderer *r, const dai_render_instance &in, const dai_vertex &v, float p[3]) {
    float total = 0;
    for (float w : v.weights) total += w;
    if (total <= 1e-4f) return;
    const bool limb = in.material < r->materials.size() && r->materials[in.material].p.nature[3] >= 1;
    DualQuat dual;
    float sum[3] = {};
    for (int k = 0; k < 4; ++k) {
        const size_t joint = in.joint_offset + std::min<uint32_t>(v.joints[k], in.joint_count - 1);
        if (v.weights[k] <= 0 || (joint + 1) * 16 > r->joints.size()) continue;
        const float *m = &r->joints[joint * 16];
        if (limb) dual.mix_in(m, v.weights[k]);
        for (int a = 0; a < 3; ++a)
            sum[a] += v.weights[k] * (m[a] * p[0] + m[4 + a] * p[1] + m[8 + a] * p[2] + m[12 + a]);
    }
    const dai_vec3 kept = limb ? dual.moved({ p[0], p[1], p[2] }) : dai_vec3{ sum[0] / total, sum[1] / total, sum[2] / total };
    p[0] = kept.x;
    p[1] = kept.y;
    p[2] = kept.z;
}

void build(const dai_renderer *r, const dai_render_instance &in, uint32_t mesh, float shaft, uint32_t leaf_size, Shape *shape) {
    const MeshEntry &e = r->meshes[mesh];
    std::vector<float> at(e.vertex_count * 3);
    const dai_vertex *vertices = r->vertices.at(e.vertex_offset);
    for (uint32_t i = 0; i < e.vertex_count; ++i) {
        const dai_vertex &v = vertices[i];
        float p[3] = { v.position.x, v.position.y, v.position.z };
        if (e.shapes) vk_add_shapes(r, in.face, v.cap, p);
        else p[1] += v.cap * shaft;
        if (in.joint_count) pose(r, in, v, p);
        std::copy_n(p, 3, &at[i * 3]);
    }
    const uint32_t count = e.index_count / 3;
    const uint32_t *indices = r->indices.at(e.first_index);
    const auto corner = [&](uint32_t triangle, int k) { return &at[indices[triangle * 3 + k] * 3]; };
    std::vector<Box> boxes(count);
    for (uint32_t t = 0; t < count; ++t)
        for (int k = 0; k < 3; ++k) boxes[t].add(corner(t, k));
    if (shape->tree.order.size() == count) refit_tree(boxes, &shape->tree);     // the same figure, moved
    else shape->tree = build_tree(boxes, leaf_size);
    shape->triangles.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t t = shape->tree.order[i];
        Triangle &out = shape->triangles[i];
        out = {};
        std::copy_n(corner(t, 0), 3, out.a);
        std::copy_n(corner(t, 1), 3, out.b);
        std::copy_n(corner(t, 2), 3, out.c);
        out.corner = e.first_index + t * 3;
    }
    shape->version = e.version;
}

} // namespace

bool Meshes::outdated(const dai_renderer *r, const Key &key, const Shape &shape) const {
    const uint32_t mesh = std::get<0>(key);
    if (mesh >= r->meshes.size() || r->meshes[mesh].version != shape.version) return true;
    const bool changes = std::get<1>(key) != 0.0f || std::get<3>(key) != 0;
    return changes && shape.last_used + KEPT_FRAMES < frame_;
}

void Meshes::begin(const dai_renderer *r) {
    ++frame_;
    moving_.clear();
    moving_nodes.clear();
    moving_triangles.clear();
    for (auto it = shapes_.begin(); it != shapes_.end();) {
        if (!outdated(r, it->first, it->second)) { ++it; continue; }
        if (!std::get<3>(it->first)) abandoned_ += it->second.triangles.size();
        it = shapes_.erase(it);
    }
    if (abandoned_ < WORTH_CLEANING || abandoned_ * 2 < triangles.size()) return;
    nodes.clear();
    triangles.clear();
    shapes_.clear();
    abandoned_ = 0;
    ++round;
}

void Meshes::append(Shape *shape, size_t node_base, size_t triangle_base, std::vector<Node> *to_nodes,
                    std::vector<Triangle> *to_triangles) {
    const uint32_t first_node = (uint32_t)(node_base + to_nodes->size());
    const uint32_t first_triangle = (uint32_t)(triangle_base + to_triangles->size());
    shape->root = first_node;
    shape->first_triangle = first_triangle;
    for (Node n : shape->tree.nodes) {
        n.first += n.count ? first_triangle : first_node;
        to_nodes->push_back(n);
    }
    to_triangles->insert(to_triangles->end(), shape->triangles.begin(), shape->triangles.end());
}

Shape *Meshes::find(const dai_renderer *r, const dai_render_instance &in, uint32_t mesh) {
    if (mesh >= r->meshes.size() || r->meshes[mesh].index_count < 3) return nullptr;
    const bool bends = in.joint_count > 0;
    const float shaft = in.param != 0.0f ? in.param / std::max(std::fabs(in.scale.y), 1e-6f) : 0.0f;
    Shape &shape = shapes_[Key{ mesh, shaft, bends ? in.joint_offset : 0, bends ? in.joint_count : 0 }];
    const bool fresh = shape.triangles.empty(), first_time = shape.last_used != frame_;
    shape.last_used = frame_;
    const uint64_t pose = r->joint_hash ^ (in.face ? r->face_hash : 0);
    if (fresh || (bends && shape.pose != pose))
        build(r, in, mesh, shaft, trees ? LEAF_TRIANGLES : r->meshes[mesh].index_count, &shape);
    shape.pose = pose;
    if (bends && first_time) {
        shape.moves = true;
        shape.structure = 0;
        moving_.push_back(&shape);
    }
    if (!bends && fresh) append(&shape, 0, 0, &nodes, &triangles);
    return &shape;
}

void Meshes::finish() {
    for (Shape *shape : moving_) append(shape, nodes.size(), triangles.size(), &moving_nodes, &moving_triangles);
}

} // namespace dairays

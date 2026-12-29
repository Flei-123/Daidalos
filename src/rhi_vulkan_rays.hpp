// What rays in a shader find (shaders/include/rays.glsl): the scene's triangles in
// trees of boxes, once per mesh, and per frame a tree over what stands where.
//
//   rhi_vulkan_ray_tree.cpp      builds the trees, knows no Vulkan
//   rhi_vulkan_ray_meshes.cpp    one tree per mesh, kept as long as the mesh
//   rhi_vulkan_ray_pictures.cpp  colours and glow of all materials in one image
//   rhi_vulkan_rays.cpp          the frame's instances, buffers and descriptors
//
// A fragment shader walks the trees, so it runs on every Vulkan 1.3 device. Where the
// card has units for rays they do the searching instead (rhi_vulkan_ray_units.hpp).
#ifndef DAI_RHI_VULKAN_RAYS_HPP
#define DAI_RHI_VULKAN_RAYS_HPP

#include "rhi_vulkan.hpp"
#include "rhi_vulkan_ray_tree.hpp"

#include <cmath>
#include <map>
#include <tuple>

namespace dairays {

// std430 layouts of shaders/include/rays.glsl. The card's own units read the corners of a
// triangle from here as well: evenly spaced, whatever lies between them.
struct Triangle {
    float a[3]; uint32_t corner;        // where its three indices start in the index buffer
    float b[3]; uint32_t unused0;
    float c[3]; uint32_t unused1;
};

struct Instance {
    float    to_mesh[3][4];     // rows of the matrix from the world into the mesh
    float    color[3], roughness;
    float    uv[4];             // tiling (0 = the material's), offset
    uint32_t root, vertices, material, flags;
    float    emissive;
    uint32_t light_map;
    uint32_t scene_root;        // of the tree over all instances, only in the first one
    uint32_t first_triangle;
};
enum InstanceFlags : uint32_t { CASTS_SHADOW = 1, CHECKER = 2, POSED = 4 };

struct Material {
    float base[4];              // rgb, alpha cutoff
    float emissive[4];          // rgb, layer of its picture or -1
    float surface[4];           // metallic, roughness, layer of the colour picture or -1, unused
    float uv[4];
    float projection[4];        // from the world instead of by uv: on, 1 / metres per repeat
};

// Something squashed flat still has a place.
inline float solid_scale(float scale) { return std::fabs(scale) < 1e-6f ? 1e-6f : scale; }

// One mesh as rays see it. A capsule's shaft and a figure's pose are part of it.
struct Shape {
    Tree tree;
    std::vector<Triangle> triangles;    // in the order of the leaves
    uint32_t root = 0, first_triangle = 0;      // after Meshes::finish()
    bool moves = false;                 // a figure that bends: made anew every frame
    uint64_t structure = 0;             // where the card's ray units find it, 0 = nowhere yet
    uint32_t version = 0;               // of the mesh it was made from
    uint64_t pose = 0;
    uint32_t last_used = 0;             // frame
};

// The trees and triangles of everything drawn, back to back. What a mesh gets
// stays where it is until `round` changes; figures that bend come behind it, anew
// every frame.
class Meshes {
public:
    // One frame: begin, find for every instance, finish.
    void begin(const dai_renderer *r);
    Shape *find(const dai_renderer *r, const dai_render_instance &in, uint32_t mesh);   // null = no triangles
    void finish();

    bool trees = true;      // false: each is a single leaf, the card's ray units search it their own way

    std::vector<Node>     nodes, moving_nodes;
    std::vector<Triangle> triangles, moving_triangles;
    uint32_t round = 0;

private:
    // mesh, stretch of a capsule's shaft, first joint and joint count of a figure
    using Key = std::tuple<uint32_t, float, uint32_t, uint32_t>;

    bool outdated(const dai_renderer *r, const Key &key, const Shape &shape) const;
    void append(Shape *shape, size_t node_base, size_t triangle_base, std::vector<Node> *to_nodes,
                std::vector<Triangle> *to_triangles);

    std::map<Key, Shape> shapes_;
    std::vector<Shape *> moving_;
    size_t abandoned_ = 0;      // triangles nobody asks for any more
    uint32_t frame_ = 0;
};

} // namespace dairays

// ---- src/rhi_vulkan_rays.cpp -----------------------------------------------
bool vk_rays_init(dai_renderer *r);     // r->rays_dsl, set 2 of the world's pipelines
bool vk_rays_active(const dai_renderer *r);
// Everything the rays of this frame can find. false = no memory, draw without.
bool vk_rays_prepare(dai_renderer *r, const dai_render_instance *inst, uint32_t count);
// Of the frame last prepared.
void vk_rays_bounds(const dai_renderer *r, float low[3], float high[3]);
void vk_rays_record(dai_renderer *r);
// Set 2 has to be bound wherever a shader names it, used or not: `any` = rays are
// drawn, otherwise it shows nothing.
void vk_rays_bind(dai_renderer *r, VkPipelineLayout layout, bool any);
void vk_rays_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_rays_destroy(dai_renderer *r);
void vk_no_rays_destroy(dai_renderer *r);

#endif

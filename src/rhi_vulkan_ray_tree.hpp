// A tree of boxes that a shader can walk (shaders/include/rays.glsl): over the
// triangles of a mesh, and over the instances of a frame. Knows no Vulkan.
#ifndef DAI_RHI_VULKAN_RAY_TREE_HPP
#define DAI_RHI_VULKAN_RAY_TREE_HPP

#include <cstdint>
#include <vector>

namespace dairays {

// A walk remembers one node per level: STACK in rays.glsl.
const uint32_t DEEPEST = 32;

struct Box {
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    void add(const float p[3]);
    void add(const Box &b);
    float half_area() const;
};

// std430 layout of RayNode in rays.glsl.
struct Node {
    float    lo[3];
    uint32_t first;     // leaf: its first item in `order` | otherwise the left child, the right one follows it
    float    hi[3];
    uint32_t count;     // of items, 0 = not a leaf
};

struct Tree {
    std::vector<Node>     nodes;    // the root first, children always behind their parent
    std::vector<uint32_t> order;    // items as the leaves hold them
};

Tree build_tree(const std::vector<Box> &items, uint32_t leaf_size);
// The same tree after the items moved; `items` by their old numbers.
void refit_tree(const std::vector<Box> &items, Tree *tree);

} // namespace dairays

#endif

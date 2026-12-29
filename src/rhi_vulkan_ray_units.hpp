// The units a graphics card has for rays (VK_KHR_ray_query). Shaders ask them instead of
// walking the trees of rhi_vulkan_ray_tree.cpp; everything else about rays is the same
// (rhi_vulkan_rays.hpp). DAI_RAY_UNITS=0 leaves them alone, to compare.
//
//   rhi_vulkan_ray_units.cpp        whether there are any, and their functions
//   rhi_vulkan_ray_structures.cpp   what they search: one structure per mesh, one over the scene
#ifndef DAI_RHI_VULKAN_RAY_UNITS_HPP
#define DAI_RHI_VULKAN_RAY_UNITS_HPP

#include "rhi_vulkan_rays.hpp"

// The renderer has them, or null: then there are none.
struct RayUnits {
    PFN_vkCreateAccelerationStructureKHR create = nullptr;
    PFN_vkDestroyAccelerationStructureKHR destroy = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR address = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR sizes = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR build = nullptr;
    VkDeviceSize scratch_alignment = 1;
};

// Belongs into the chain a device is created with, from `addresses` on.
struct RayUnitsFeatures {
    VkPhysicalDeviceBufferDeviceAddressFeatures addresses{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES };
    VkPhysicalDeviceAccelerationStructureFeaturesKHR structures{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
    VkPhysicalDeviceRayQueryFeaturesKHR queries{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
};

// True where the card has units for rays; `extensions` and `features` are what they need.
bool vk_ray_units_ask(VkPhysicalDevice phys, const std::vector<VkExtensionProperties> &offered,
                      std::vector<const char *> *extensions, RayUnitsFeatures *features);
void vk_ray_units_init(dai_renderer *r);        // after the device was created with them
void vk_ray_units_destroy(dai_renderer *r);

const VkBufferUsageFlags RAY_STRUCTURE_INPUT =
    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

namespace dairays {

// The order is that of gRayInstances, which the units answer with.
struct Placed {
    const dai_render_instance *in;
    Shape *shape;
    bool holes;         // cut out by a picture: the shader has to look
};

struct Structures;
Structures *structures_create();
// Before the frame is recorded. false = no memory.
bool structures_prepare(dai_renderer *r, Structures *s, const Meshes &meshes, const std::vector<Placed> &placed);
// `triangles` holds those of `meshes`. Outside of any pass.
void structures_record(dai_renderer *r, Structures *s, const GpuBuffer &triangles);
VkAccelerationStructureKHR structures_scene(const dai_renderer *r, const Structures *s);    // of this frame
void structures_destroy(dai_renderer *r, Structures *s);

} // namespace dairays

#endif

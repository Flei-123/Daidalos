#include "rhi_vulkan_ray_units.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

const char *const NEEDED[] = { VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
                               VK_KHR_RAY_QUERY_EXTENSION_NAME };

bool switched_off() {
    const char *wish = std::getenv("DAI_RAY_UNITS");
    return wish && !std::strcmp(wish, "0");
}

bool has(const std::vector<VkExtensionProperties> &offered, const char *name) {
    return std::any_of(offered.begin(), offered.end(),
                       [&](const VkExtensionProperties &e) { return !std::strcmp(e.extensionName, name); });
}

template <class Function>
void load(const dai_renderer *r, const char *name, Function *out) {
    *out = reinterpret_cast<Function>(vkGetDeviceProcAddr(r->dev, name));
}

} // namespace

bool vk_ray_units_ask(VkPhysicalDevice phys, const std::vector<VkExtensionProperties> &offered,
                      std::vector<const char *> *extensions, RayUnitsFeatures *features) {
    if (switched_off() || !std::all_of(std::begin(NEEDED), std::end(NEEDED), [&](const char *n) { return has(offered, n); }))
        return false;
    features->addresses.pNext = &features->structures;
    features->structures.pNext = &features->queries;
    VkPhysicalDeviceFeatures2 found{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    found.pNext = &features->addresses;
    vkGetPhysicalDeviceFeatures2(phys, &found);
    if (!features->addresses.bufferDeviceAddress || !features->structures.accelerationStructure || !features->queries.rayQuery)
        return false;
    // what else the card can do stays off
    features->addresses.bufferDeviceAddressCaptureReplay = features->addresses.bufferDeviceAddressMultiDevice = VK_FALSE;
    features->structures.accelerationStructureCaptureReplay = features->structures.accelerationStructureIndirectBuild = VK_FALSE;
    features->structures.accelerationStructureHostCommands = VK_FALSE;
    features->structures.descriptorBindingAccelerationStructureUpdateAfterBind = VK_FALSE;
    extensions->insert(extensions->end(), std::begin(NEEDED), std::end(NEEDED));
    return true;
}

void vk_ray_units_init(dai_renderer *r) {
    RayUnits *u = r->ray_units = new RayUnits();
    load(r, "vkCreateAccelerationStructureKHR", &u->create);
    load(r, "vkDestroyAccelerationStructureKHR", &u->destroy);
    load(r, "vkGetAccelerationStructureDeviceAddressKHR", &u->address);
    load(r, "vkGetAccelerationStructureBuildSizesKHR", &u->sizes);
    load(r, "vkCmdBuildAccelerationStructuresKHR", &u->build);
    VkPhysicalDeviceAccelerationStructurePropertiesKHR limits{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR };
    VkPhysicalDeviceProperties2 all{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    all.pNext = &limits;
    vkGetPhysicalDeviceProperties2(r->phys, &all);
    u->scratch_alignment = std::max(1u, limits.minAccelerationStructureScratchOffsetAlignment);
}

void vk_ray_units_destroy(dai_renderer *r) {
    delete r->ray_units;
    r->ray_units = nullptr;
}

extern "C" int dai_render_ray_units(dai_renderer *r) { return r && r->ray_units ? 1 : 0; }

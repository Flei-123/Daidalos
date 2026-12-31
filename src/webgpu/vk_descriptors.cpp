// Descriptor set layouts, pools and sets: kept as written, turned into bind groups
// only when a draw needs them (bind_groups.cpp).
#include "objects.hpp"

#include <algorithm>

using namespace daiweb;

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo *info,
                                                           const VkAllocationCallbacks *, VkDescriptorSetLayout *out) {
    DescriptorSetLayout *l = new DescriptorSetLayout();
    l->bindings.assign(info->pBindings, info->pBindings + info->bindingCount);
    *out = handle<VkDescriptorSetLayout>(l);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorSetLayout(VkDevice, VkDescriptorSetLayout layout, const VkAllocationCallbacks *) {
    delete object<DescriptorSetLayout>(layout);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorPool(VkDevice, const VkDescriptorPoolCreateInfo *,
                                                      const VkAllocationCallbacks *, VkDescriptorPool *out) {
    *out = handle<VkDescriptorPool>(new DescriptorPool());
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorPool(VkDevice, VkDescriptorPool pool, const VkAllocationCallbacks *) {
    DescriptorPool *p = object<DescriptorPool>(pool);
    if (!p) return;
    for (DescriptorSet *s : p->sets) {
        s->forget_groups();
        delete s;
    }
    delete p;
}

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo *info, VkDescriptorSet *out) {
    DescriptorPool *p = object<DescriptorPool>(info->descriptorPool);
    for (uint32_t i = 0; i < info->descriptorSetCount; ++i) {
        DescriptorSet *s = new DescriptorSet();
        s->layout = object<DescriptorSetLayout>(info->pSetLayouts[i]);
        p->sets.push_back(s);
        out[i] = handle<VkDescriptorSet>(s);
    }
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkUpdateDescriptorSets(VkDevice, uint32_t count, const VkWriteDescriptorSet *writes,
                                                  uint32_t, const VkCopyDescriptorSet *) {
    for (uint32_t i = 0; i < count; ++i) {
        const VkWriteDescriptorSet &w = writes[i];
        DescriptorSet *set = object<DescriptorSet>(w.dstSet);
        for (uint32_t e = 0; e < w.descriptorCount; ++e) {
            Descriptor &d = set->slots[w.dstBinding * ARRAY_ROOM + w.dstArrayElement + e];
            d = Descriptor();
            if (w.pImageInfo) d.image = w.pImageInfo[e];
            if (w.pBufferInfo) d.buffer = w.pBufferInfo[e];
        }
        set->forget_groups();
    }
}

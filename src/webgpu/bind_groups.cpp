// From the descriptor sets bound at a draw to the bind groups the pipeline wants.
#include "commands.hpp"

using namespace daiweb;

namespace daiweb {
namespace {

const uint64_t RING_SLOTS = 32768;      // far more draws than one frame has

// Stand-ins where the renderer wrote nothing: Vulkan allows that for what a draw
// never reads, a bind group does not.
WGPUTextureView dummy_view(const Declared &d) {
    static std::map<int, WGPUTextureView> made;
    const int key = (int)d.dimension * 16 + (int)d.sample * 2 + d.multisampled;
    auto found = made.find(key);
    if (found != made.end()) return found->second;
    WGPUTextureDescriptor t = WGPU_TEXTURE_DESCRIPTOR_INIT;
    t.usage = WGPUTextureUsage_TextureBinding;
    if (d.multisampled) t.usage |= WGPUTextureUsage_RenderAttachment;
    t.dimension = d.dimension == WGPUTextureViewDimension_3D ? WGPUTextureDimension_3D : WGPUTextureDimension_2D;
    const bool cube = d.dimension == WGPUTextureViewDimension_Cube || d.dimension == WGPUTextureViewDimension_CubeArray;
    t.size = { 1, 1, cube ? 6u : 1u };
    t.format = d.sample == WGPUTextureSampleType_Depth ? WGPUTextureFormat_Depth32Float
             : d.sample == WGPUTextureSampleType_Uint ? WGPUTextureFormat_R32Uint : WGPUTextureFormat_RGBA8Unorm;
    t.sampleCount = d.multisampled ? 4 : 1;
    WGPUTextureViewDescriptor v = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    v.dimension = d.dimension;
    return made[key] = wgpuTextureCreateView(wgpuDeviceCreateTexture(context().device, &t), &v);
}

WGPUSampler dummy_sampler(Kind kind) {
    static WGPUSampler plain = nullptr, comparing = nullptr;
    WGPUSampler &s = kind == Kind::Comparison ? comparing : plain;
    if (s) return s;
    WGPUSamplerDescriptor d = WGPU_SAMPLER_DESCRIPTOR_INIT;
    if (kind == Kind::Comparison) d.compare = WGPUCompareFunction_Always;
    return s = wgpuDeviceCreateSampler(context().device, &d);
}

WGPUSampler sampler_for(const Declared &d, Sampler *s) {
    if (!s) return dummy_sampler(d.kind);
    if (!d.unfiltered) return s->filtering;
    if (!s->nearest) {
        WGPUSamplerDescriptor n = s->descriptor;
        n.magFilter = n.minFilter = WGPUFilterMode_Nearest;
        n.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        n.maxAnisotropy = 1;
        s->nearest = wgpuDeviceCreateSampler(context().device, &n);
    }
    return s->nearest;
}

const Descriptor *slot_of(const DescriptorSet *set, uint32_t binding) {
    if (!set) return nullptr;
    const auto found = set->slots.find(binding);
    return found == set->slots.end() ? nullptr : &found->second;
}

void fill_entry(const Declared &d, const DescriptorSet *set, WGPUBindGroupEntry *entry) {
    const bool sampler = d.kind == Kind::Sampler || d.kind == Kind::Comparison;
    const Descriptor *slot = slot_of(set, sampler ? d.binding - SAMPLER_BINDINGS : d.binding);
    entry->binding = d.binding;
    if (sampler) {
        entry->sampler = sampler_for(d, slot ? object<Sampler>(slot->image.sampler) : nullptr);
    } else if (d.kind == Kind::Texture) {
        const ImageView *view = slot ? object<ImageView>(slot->image.imageView) : nullptr;
        const bool fits = view && view->dimension == d.dimension;
        if (view && !fits)
            report("a picture of another shape is bound", "binding " + std::to_string(d.binding) + " wants "
                   + std::to_string((int)d.dimension) + ", got " + std::to_string((int)view->dimension));
        entry->textureView = fits ? view->view : dummy_view(d);
    } else {
        const Buffer *buffer = slot ? object<Buffer>(slot->buffer.buffer) : nullptr;
        if (!buffer) return report("a buffer is missing", "binding " + std::to_string(d.binding));
        entry->buffer = buffer->gpu;
        entry->offset = slot->buffer.offset;
        entry->size = slot->buffer.range == VK_WHOLE_SIZE ? buffer->size - slot->buffer.offset
                                                          : (slot->buffer.range + 3) & ~VkDeviceSize(3);
    }
}

void check_shared(const Pipeline &p, uint32_t group, const DescriptorSet *set) {
    for (const SharedSampler &s : p.shared) {
        if (s.group != group) continue;
        const Descriptor *a = slot_of(set, s.borrower - SAMPLER_BINDINGS), *b = slot_of(set, s.lender - SAMPLER_BINDINGS);
        if (a && b && a->image.sampler != b->image.sampler)
            report("two pictures that share a sampler were given different ones", "binding " + std::to_string(s.borrower));
    }
}

WGPUBindGroup make_group(const Pipeline &p, uint32_t group, const DescriptorSet *set) {
    const GroupShape &shape = p.groups[group];
    check_shared(p, group, set);
    std::vector<WGPUBindGroupEntry> entries;
    for (const Declared &d : shape.entries) {
        WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
        if (group == PUSH_GROUP && d.binding == PUSH_BINDING) {
            entry.binding = d.binding;
            entry.buffer = push_ring();
            entry.size = PUSH_SLOT;
        } else {
            fill_entry(d, set, &entry);
        }
        entries.push_back(entry);
    }
    WGPUBindGroupDescriptor g = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    g.layout = shape.layout;
    g.entryCount = entries.size();
    g.entries = entries.data();
    return wgpuDeviceCreateBindGroup(context().device, &g);
}

// A group without a set behind it (push constants only, or nothing) is kept here.
WGPUBindGroup group_for(const Pipeline &p, uint32_t group, DescriptorSet *set) {
    static std::map<WGPUBindGroupLayout, WGPUBindGroup> unbound;
    auto &cache = set ? set->groups : unbound;
    const auto found = cache.find(p.groups[group].layout);
    if (found != cache.end()) return found->second;
    return cache[p.groups[group].layout] = make_group(p, group, set);
}

// The dynamic offsets of a group, in the order of the bindings the shader declares.
std::vector<uint32_t> offsets_for(CommandBuffer &cb, uint32_t group) {
    std::vector<uint32_t> out;
    const BoundSet &bound = cb.sets[group];
    for (const Declared &d : cb.pipeline->groups[group].entries) {
        if (group == PUSH_GROUP && d.binding == PUSH_BINDING) {
            out.push_back(cb.push_offset);
            continue;
        }
        if (d.kind != Kind::Uniform || !bound.set) continue;
        uint32_t index = 0;
        for (const auto &b : bound.set->layout->bindings) {
            if (b.descriptorType != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC) continue;
            if (b.binding * ARRAY_ROOM < d.binding) ++index;
            else if (b.binding * ARRAY_ROOM == d.binding)
                out.push_back(index < bound.offsets.size() ? bound.offsets[index] : 0);
        }
    }
    return out;
}

void take_push_slot(CommandBuffer &cb) {
    static uint64_t next = 0;
    cb.push_offset = (uint32_t)(next++ % RING_SLOTS * PUSH_SLOT);
    cb.pushed.push_back({ cb.push_offset, std::vector<uint8_t>(cb.push, cb.push + PUSH_SLOT) });
    cb.push_changed = false;
}

bool reads_push(const Pipeline &p) {
    for (const Declared &d : p.groups[PUSH_GROUP].entries)
        if (d.binding == PUSH_BINDING) return true;
    return false;
}

} // namespace

WGPUBuffer push_ring() {
    static WGPUBuffer ring = nullptr;
    if (ring) return ring;
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = RING_SLOTS * PUSH_SLOT;
    d.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    return ring = wgpuDeviceCreateBuffer(context().device, &d);
}

void bind_for_draw(CommandBuffer &cb) {
    const bool push = reads_push(*cb.pipeline) && cb.push_changed;
    if (push) take_push_slot(cb);
    if (!push && !cb.pipeline_changed && !cb.sets_changed) return;
    for (uint32_t group = 0; group < GROUPS; ++group) {
        if (!cb.pipeline->groups[group].layout) continue;
        DescriptorSet *set = cb.sets[group].set;
        if (set)
            for (const auto &slot : set->slots) cb.uses(object<Buffer>(slot.second.buffer.buffer));
        const std::vector<uint32_t> offsets = offsets_for(cb, group);
        wgpuRenderPassEncoderSetBindGroup(cb.pass, group, group_for(*cb.pipeline, group, set), offsets.size(), offsets.data());
    }
    cb.pipeline_changed = cb.sets_changed = false;
}

} // namespace daiweb

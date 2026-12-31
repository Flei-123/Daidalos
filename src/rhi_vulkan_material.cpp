// Daidalos - Vulkan backend: materials. One descriptor set with a sampler per
// map; the numbers ride in push constants, so switching material costs one
// descriptor bind and no buffer traffic.

#include "dai_baked_light.h"
#include "rhi_vulkan_glass.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

static void write_maps(dai_renderer *r, VkDescriptorSet set, const VkImageView views[MATERIAL_MAPS]) {
    VkDescriptorImageInfo info[MATERIAL_MAPS]{};
    VkWriteDescriptorSet w[MATERIAL_MAPS]{};
    for (uint32_t i = 0; i < MATERIAL_MAPS; ++i) {
        info[i] = { r->tex_sampler, views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w[i].dstSet = set; w[i].dstBinding = i; w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &info[i];
    }
    vkUpdateDescriptorSets(r->dev, MATERIAL_MAPS, w, 0, nullptr);
}

bool vk_take_set(dai_renderer *r, VkDescriptorSet *set) {
    if (!r->spare_sets.empty()) {
        *set = r->spare_sets.back();
        r->spare_sets.pop_back();
        return true;
    }
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = r->mat_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &r->mat_dsl;
    if (vkAllocateDescriptorSets(r->dev, &ai, set) == VK_SUCCESS) return true;
    *set = VK_NULL_HANDLE;
    return false;
}

void vk_refuse(dai_renderer *r, const char *why) {
    ++r->refusals;
    std::snprintf(r->shortage, sizeof(r->shortage), "%s", why);
    std::snprintf(r->err, sizeof(r->err), "%s", why);
}

static void refuse_material(dai_renderer *r) {
    char why[96];
    std::snprintf(why, sizeof(why), "out of material descriptor sets (max %u materials at once)", DAI_MAX_MATERIALS);
    vk_refuse(r, why);
}

// A descriptor set that points at ONE texture, for draws that name a texture
// rather than a material - which is what the UI does.
//
// This used to be faked by scanning the material table for something that
// happened to use the same texture, falling back to material 0 when nothing
// did. A font atlas is created directly and belongs to no material, so it
// always hit that fallback and every glyph was drawn with the default white
// texture: text came out as rows of solid white boxes, on every platform. It
// survived because the UI tests count vertices and nobody looked at the
// screenshots.
//
// The set is built once per texture and kept on the entry.
VkDescriptorSet vk_texture_set(dai_renderer *r, uint32_t tex) {
    if (!r || tex >= r->textures.size()) tex = 0;
    TextureEntry &t = r->textures[tex];
    if (t.ui_set != VK_NULL_HANDLE) return t.ui_set;
    if (t.view == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    if (!vk_take_set(r, &t.ui_set)) return VK_NULL_HANDLE;

    // The UI samples only the first binding, but all of them must be written or
    // the set is incomplete and validation objects.
    VkImageView views[MATERIAL_MAPS];
    std::fill_n(views, MATERIAL_MAPS, t.view);
    write_maps(r, t.ui_set, views);
    return t.ui_set;
}

static bool build_material_set(dai_renderer *r, MaterialEntry &m) {
    // Rewrite an existing set rather than allocating a second one. Swapping a
    // texture used to leak a set per call, and the pool is a fixed size - a
    // few hundred material edits in an editor would run it dry.
    if (m.set == VK_NULL_HANDLE) {
        if (!vk_take_set(r, &m.set)) return false;
    } else vk_frames_wait(r);   // one of them may still read the set

    VkImageView views[MATERIAL_MAPS];
    for (uint32_t i = 0; i < MATERIAL_MAPS; ++i)
        views[i] = r->textures[m.tex[i] < r->textures.size() ? m.tex[i] : 0].view;
    write_maps(r, m.set, views);
    return true;
}

// Which maps there are, for the shader: an empty slot holds the white default.
static void count_maps(MaterialEntry &m) {
    const bool any = std::any_of(m.tex, m.tex + MATERIAL_MAPS, [](dai_texture t) { return t != 0; });
    m.p.extra[1] = any ? 1.0f : 0.0f;
    m.p.extra[2] = m.tex[MAP_NORMAL] ? 1.0f : 0.0f;
    if (!m.tex[MAP_DETAIL]) m.p.detail[1] = 0.0f;
}

static float or_default(float value, float fallback) { return value > 0.0f ? value : fallback; }

// Glass does not burn, so what burns and what bends light share their place.
static void set_nature(MaterialEntry &m, float a, float b, float c, float d) {
    m.p.nature[0] = a;
    m.p.nature[1] = b;
    m.p.nature[2] = c;
    m.p.nature[3] = d;
}

// The numbers of a material as the shader wants them. Metres per repeat go in,
// the RECIPROCAL comes out: a division per pixel per map for a number that
// changes once per material is a division too many.
static void fill_push(MaterialEntry &m, const dai_material_desc &d) {
    const bool anti_tile = (d.flags & DAI_MAT_ANTI_TILE) != 0, projected = (d.flags & DAI_MAT_TRIPLANAR) != 0;
    m.p = {
        { d.base_color.x, d.base_color.y, d.base_color.z, d.alpha_cutoff },
        { d.emissive.x, d.emissive.y, d.emissive.z, (float)d.flags },
        { d.metallic, or_default(d.roughness, 1.0f), d.normal_strength,
          std::clamp(d.transparency, 0.0f, 1.0f) },
        { d.occlusion, 0.0f, 0.0f, 0.0f },
        { d.uv_scale.x != 0.0f ? d.uv_scale.x : 1.0f, d.uv_scale.y != 0.0f ? d.uv_scale.y : 1.0f, d.uv_offset.x, d.uv_offset.y },
        { projected ? 1.0f : 0.0f, 1.0f / or_default(d.triplanar_scale, 1.0f),
          std::clamp(or_default(d.triplanar_blend, 4.0f), 1.0f, 16.0f),
          std::clamp(d.transparency > 0 ? d.emissive_rim : d.translucency, 0.0f, 1.0f) },
        { or_default(d.detail_repeat, DAI_DETAIL_REPEAT), d.detail_strength, anti_tile ? 1.0f : 0.0f, std::clamp(d.foliage, 0.0f, 8.0f) },
    };
    if (d.transparency > 0) set_nature(m, std::max(d.thickness, 0.0f), or_default(d.refraction, DAI_REFRACTION_GLASS), std::clamp(d.cracks, 0.0f, 1.0f), std::clamp(d.drops, 0.0f, 1.0f));
    else set_nature(m, std::clamp(d.charred, 0.0f, 1.0f), std::max(d.embers, 0.0f), std::clamp(d.slime, 0.0f, 1.0f),
                    (float)d.nature + 0.49f * std::clamp(d.moisture, 0.0f, 1.0f));
    count_maps(m);
    if (d.name) std::snprintf(m.name, sizeof(m.name), "%s", d.name);
}

static void fill_maps(dai_texture out[MATERIAL_MAPS], const dai_material_desc &d) {
    out[MAP_BASE_COLOR] = d.base_color_tex;
    out[MAP_ORM] = d.orm_tex;
    out[MAP_NORMAL] = d.normal_tex;
    out[MAP_EMISSIVE] = d.emissive_tex;
    out[MAP_DETAIL] = d.detail_tex;
}

// Without this, destroying a texture leaves a dangling image view in a set the
// next frame will bind - which is a validation error at best and a GPU fault
// at worst.
void vk_material_forget_texture(dai_renderer *r, dai_texture tex) {
    if (r->particle_texture == tex) dai_render_particle_atlas(r, 0, 1, 1);
    for (MaterialEntry &m : r->materials) {
        if (std::find(m.tex, m.tex + MATERIAL_MAPS, tex) == m.tex + MATERIAL_MAPS) continue;
        std::replace(m.tex, m.tex + MATERIAL_MAPS, tex, (dai_texture)0);
        count_maps(m);
        build_material_set(r, m);
    }
}

bool vk_material_rebind(dai_renderer *r, MaterialEntry &m) {
    count_maps(m);
    return build_material_set(r, m);
}

bool vk_cut_out(const dai_renderer *r, const DrawRange &g) {
    const MaterialPush &p = r->materials[g.material].p;
    return g.fading || p.base_color[3] > 0.0f || p.detail[3] > 0.0f;
}

// Without maps the ways to read them mean nothing.
// A browser takes seconds to compile each variant of the scene shader. These two switches change
// no pixel where they are not needed (white default maps, an instance that does not fade), so
// there they are always on and a scene needs a quarter of the variants.
#ifdef __EMSCRIPTEN__
constexpr uint32_t ALWAYS_IN_LOOK = SCENE_MAPS | SCENE_PATTERN;
#else
constexpr uint32_t ALWAYS_IN_LOOK = 0;
#endif

static uint32_t look_of(const dai_renderer *r, uint32_t material, bool fading, bool shaped, bool bends, bool worn) {
    const MaterialPush &p = r->materials[material].p;
    uint32_t looks = ALWAYS_IN_LOOK | (fading || p.detail[3] > 0 ? SCENE_PATTERN : 0) | (shaped ? SCENE_FACE : 0);
    if (vk_is_glass(r, material)) looks |= (bends ? SCENE_BENDS : 0) | (worn ? SCENE_WORN : 0);
    else looks |= (p.nature[0] > 0 ? SCENE_CHARRED : 0) | (p.nature[2] > 0 ? SCENE_SLIME : 0) | (p.nature[3] >= 1 ? SCENE_LIVING : 0);
    if (p.extra[1] < 0.5f) return looks;
    return looks | SCENE_MAPS | (p.tri[0] > 0.5f ? SCENE_TRIPLANAR : 0) | (p.detail[2] > 0.5f ? SCENE_ANTI_TILING : 0);
}

uint32_t vk_material_bits(const dai_renderer *r, const DrawRange &g) {
    return look_of(r, g.material, g.fading, r->meshes[g.mesh].shapes != 0, g.bends, g.worn);
}

std::vector<uint32_t> vk_material_looks(const dai_renderer *r, Looks kind) {
    if (kind == Looks::None) return { 0 };
    const bool faces = std::any_of(r->meshes.begin(), r->meshes.end(), [](const MeshEntry &m) { return m.shapes != 0; });
    const bool fades = std::any_of(r->meshes.begin(), r->meshes.end(), [](const MeshEntry &m) { return m.lod_count != 0; });
    std::vector<uint32_t> out;
    for (uint32_t material = 0; material < r->materials.size(); ++material) {
        const MaterialPush &p = r->materials[material].p;
        const bool glass = vk_is_glass(r, material);
        for (int variant = 0; variant < 4; ++variant) {
            const bool shaped = variant & 1, fading = variant & 2;
            if ((shaped && !faces) || (fading && !fades)) continue;
            const bool cut = fading || p.base_color[3] > 0.0f || p.detail[3] > 0.0f;
            if (kind == Looks::Glass ? !glass : glass || (kind == Looks::CutOut && !cut)) continue;
            out.push_back(look_of(r, material, fading, shaped, false, false));
            if (glass) out.push_back(look_of(r, material, fading, shaped, true, false));
            if (glass) out.push_back(look_of(r, material, fading, shaped, true, true));
        }
    }
    return out;
}

extern "C" {

void dai_render_material_shape(dai_renderer *r, dai_material mat, float aspect) {
    if (r && mat && mat < r->materials.size()) r->materials[mat].shape = aspect;
}

void dai_render_material_destroy(dai_renderer *r, dai_material mat) {
    if (!r || !mat || mat >= r->materials.size()) return;  // 0 is the default
    MaterialEntry &m = r->materials[mat];
    if (!m.set) return;
    vk_display_forget_material(r, mat);
    std::fill_n(m.tex, MATERIAL_MAPS, (dai_texture)0);
    m.name[0] = 0;
    // The descriptor set is kept and rewritten on reuse: allocating from the
    // pool is the part that is capped, freeing it back is not worth the
    // bookkeeping when the slot is about to be handed out again.
    r->free_materials.push_back(mat);
}

uint32_t dai_render_material_count(dai_renderer *r) { return r ? (uint32_t)r->materials.size() : 0; }
uint32_t dai_render_material_live(dai_renderer *r) {
    return r ? (uint32_t)(r->materials.size() - r->free_materials.size()) : 0;
}

uint32_t dai_render_refusals(dai_renderer *r, const char **why) {
    if (why) *why = r ? r->shortage : "";
    return r ? r->refusals : 0;
}

dai_material_desc dai_material_desc_default(void) {
    dai_material_desc d{};
    d.base_color = { 1, 1, 1 };
    d.metallic = 0.0f;
    d.roughness = 1.0f;
    d.normal_strength = 1.0f;
    d.occlusion = 1.0f;
    d.uv_scale = { 1.0f, 1.0f };
    d.uv_offset = { 0.0f, 0.0f };
    d.triplanar_scale = 1.0f;      /* one repeat per metre                     */
    d.triplanar_blend = 4.0f;      /* hides the corner without smearing        */
    d.detail_repeat = DAI_DETAIL_REPEAT;
    d.detail_strength = 1.0f;
    return d;
}

dai_material dai_render_material_create(dai_renderer *r, const dai_material_desc *desc) {
    if (!r || !desc) return 0;
    MaterialEntry m{};
    fill_maps(m.tex, *desc);
    fill_push(m, *desc);
    // A recycled slot already owns a descriptor set; reusing it is what keeps
    // repeated model loads from exhausting the pool.
    if (!r->free_materials.empty()) {
        uint32_t slot = r->free_materials.back();
        r->free_materials.pop_back();
        m.set = r->materials[slot].set;
        r->materials[slot] = m;
        if (!build_material_set(r, r->materials[slot])) {
            std::snprintf(r->err, sizeof(r->err), "rebinding a recycled material failed");
            return 0;
        }
        return (dai_material)slot;
    }
    // The pool also holds the UI's sets, so the limit is counted here and not left to the pool.
    if (r->materials.size() >= DAI_MAX_MATERIALS || !build_material_set(r, m)) {
        refuse_material(r);
        return 0;
    }
    r->materials.push_back(m);
    return (dai_material)(r->materials.size() - 1);
}

dai_result dai_render_material_update(dai_renderer *r, dai_material mat,
                                      const dai_material_desc *desc) {
    if (!r || !desc) return DAI_ERR_INVALID_ARG;
    if (mat >= r->materials.size()) return DAI_ERR_NOT_FOUND;
    MaterialEntry &m = r->materials[mat];

    // Textures unchanged -> the descriptor set stays valid and this is a pure
    // memory write. That is the fast path, and it is the one an animated
    // uv_offset takes every single frame.
    dai_texture maps[MATERIAL_MAPS];
    fill_maps(maps, *desc);
    const bool same_maps = std::equal(maps, maps + MATERIAL_MAPS, m.tex);
    std::copy_n(maps, MATERIAL_MAPS, m.tex);
    fill_push(m, *desc);
    if (same_maps) return DAI_OK;

    if (build_material_set(r, m)) return DAI_OK;
    refuse_material(r);
    return DAI_ERR_OUT_OF_MEMORY;
}

dai_result dai_render_material_surface(dai_renderer *r, dai_material mat, dai_material_surface *out) {
    if (!r || !out) return DAI_ERR_INVALID_ARG;
    if (mat >= r->materials.size()) return DAI_ERR_NOT_FOUND;
    const MaterialEntry &m = r->materials[mat];
    auto average = [&](MaterialMap map) { return r->textures[m.tex[map] < r->textures.size() ? m.tex[map] : 0].average; };
    const float *base = average(MAP_BASE_COLOR), *orm = average(MAP_ORM), *glow = average(MAP_EMISSIVE);
    *out = {
        { m.p.base_color[0] * base[0], m.p.base_color[1] * base[1], m.p.base_color[2] * base[2] },
        { m.p.emissive[0] * glow[0], m.p.emissive[1] * glow[1], m.p.emissive[2] * glow[2] },
        m.p.scalars[0] * orm[2], m.p.scalars[1] * orm[1], base[3], m.p.base_color[3] > 0.0f,
        m.p.scalars[3], m.p.scalars[3] > 0 ? 0.0f : m.p.tri[3],
        { m.p.base_color[0], m.p.base_color[1], m.p.base_color[2] },
    };
    return DAI_OK;
}

void dai_render_particle_atlas(dai_renderer *r, dai_texture tex, uint32_t cols, uint32_t rows) {
    if (!r) return;
    const bool given = tex && tex < r->textures.size();
    r->particle_texture = given ? tex : 0;
    r->particle_atlas[0] = given && cols ? (float)cols : 1.0f;
    r->particle_atlas[1] = given && rows ? (float)rows : 1.0f;
    r->particle_atlas[2] = given ? 1.0f : 0.0f;
}

} // extern "C"

// Called once during renderer creation: a 1x1 white texture, a flat normal
// map, and the default material - so every code path has something valid to
// bind and "no texture" never becomes a special case in the shader.
bool vk_init_default_material(dai_renderer *r) {
    const uint8_t white[4] = { 255, 255, 255, 255 };
    const uint8_t flat[4]  = { 128, 128, 255, 255 };
    // note: the first texture legitimately gets handle 0, so success is
    // checked through the registry, not through the returned handle
    dai_render_texture_create(r, white, 1, 1, 0);                       // 0: white
    dai_render_texture_create(r, flat, 1, 1, 0);                        // 1: flat normal
    if (r->textures.size() < 2) return false;
    dai_material_desc d = dai_material_desc_default();
    d.name = "default";
    MaterialEntry m{};
    // build material 0 by hand so it gets index 0 even if creation order changes
    m.p.base_color[0] = m.p.base_color[1] = m.p.base_color[2] = 1.0f;
    m.p.scalars[1] = 1.0f; m.p.scalars[2] = 1.0f; m.p.scalars[3] = 0.0f;
    m.p.extra[0] = 1.0f;
    std::snprintf(m.name, sizeof(m.name), "default");
    if (!build_material_set(r, m)) return false;
    r->materials.push_back(m);
    return true;
}

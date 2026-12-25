// The pipelines that draw the world (sky, meshes, shadows, particles) into the
// HDR target and the overlays (lines, UI) into the display target.

#include "rhi_vulkan_pipeline.hpp"

#include <cstddef>

namespace {

struct MeshLayout {
    VkVertexInputBindingDescription binds[2];
    VkVertexInputAttributeDescription attrs[15];
    MeshLayout() {
        binds[0] = { 0, sizeof(dai_vertex), VK_VERTEX_INPUT_RATE_VERTEX };
        binds[1] = { 1, sizeof(dai_render_instance), VK_VERTEX_INPUT_RATE_INSTANCE };
        attrs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_vertex, position) };
        attrs[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_vertex, normal) };
        attrs[2] = { 2, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_vertex, cap) };
        attrs[3] = { 3, 0, VK_FORMAT_R32G32_SFLOAT,    offsetof(dai_vertex, u) };
        attrs[4] = { 4, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, position) };
        attrs[5] = { 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_render_instance, rotation) };
        attrs[6] = { 6, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, scale) };
        attrs[7] = { 7, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, color) };
        attrs[8] = { 8, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, param) };
        attrs[9] = { 9, 1, VK_FORMAT_R32_UINT,            offsetof(dai_render_instance, flags) };
        attrs[10] = { 10, 0, VK_FORMAT_R8G8B8A8_UINT,     offsetof(dai_vertex, joints) };
        attrs[11] = { 11, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_vertex, weights) };
        attrs[12] = { 12, 1, VK_FORMAT_R32G32_UINT,       offsetof(dai_render_instance, joint_offset) };
        // uv_scale and uv_offset are adjacent floats, so one vec4 attribute
        // carries both and the instance stream grows by 16 bytes, not 32.
        attrs[13] = { 13, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_render_instance, uv_scale) };
        attrs[14] = { 14, 1, VK_FORMAT_R32_UINT, offsetof(dai_render_instance, light_map) };
    }
    void apply(PipelineSpec *s) const {
        s->binds = binds; s->bind_count = 2;
        s->attrs = attrs; s->attr_count = 15;
    }
};

bool build_world(dai_renderer *r) {
    MeshLayout vl;
    PipelineSpec mesh;
    mesh.vert = "mesh.vert.spv"; mesh.frag = "mesh.frag.spv";
    mesh.layout = r->layout;
    mesh.cull = VK_CULL_MODE_BACK_BIT;
    mesh.color = r->hdr_format;
    vl.apply(&mesh);

    // sky: no vertex input, at the far end of the depth range, so it is only
    // computed where nothing stands in front of it
    PipelineSpec sky = mesh;
    sky.vert = "sky.vert.spv"; sky.frag = "sky.frag.spv";
    sky.bind_count = sky.attr_count = 0;
    sky.cull = VK_CULL_MODE_NONE;
    sky.depth_write = false;
    sky.depth_op = VK_COMPARE_OP_LESS_OR_EQUAL;

    // shadow: depth only, NOTHING culled, depth clamp so casters behind the
    // light plane survive.
    //
    // Culling the FRONT faces here is the classic acne dodge: the map then
    // holds the caster's far side, so a surface can never shadow itself. It
    // also detaches every shadow from its object. The occluder nearest the
    // contact point becomes the caster's BACK face, which meets the receiver at
    // zero depth difference, so ANY bias opens a bright gap between a crate and
    // its own shadow - measured at 66 mm for a crate 7 m away and 1.14 m for
    // one 50 m away (tests/test_shadow_contact.cpp). Keeping the light facing
    // surface instead puts the entire thickness of the caster between occluder
    // and receiver, and the acne that would let back in is what the normal
    // offset in mesh.frag is for - measured: it holds, with a factor of four
    // to spare.
    //
    // NONE rather than BACK so that single sided geometry - a plane, an
    // imported wall, a leaf card - still casts. It costs ~4% of a frame in the
    // visual tests on llvmpipe, and less than that on a GPU.
    PipelineSpec shadow = mesh;
    shadow.vert = "shadow.vert.spv"; shadow.frag = nullptr;
    shadow.cull = VK_CULL_MODE_NONE;
    shadow.depth_clamp = true;
    shadow.color = VK_FORMAT_UNDEFINED;
    PipelineSpec shadow_fading = shadow;
    shadow_fading.frag = "shadow_fading.frag.spv";

    // What stands in front is known before a surface is lit, so every pixel is
    // lit once however many surfaces lie behind it.
    PipelineSpec depth = mesh;
    depth.frag = nullptr;
    depth.blend = Blend::DepthOnly;
    PipelineSpec holes = mesh;
    holes.blend = Blend::DepthOnly;
    holes.pass = SCENE_ONLY_HOLES;
    // Equal, not less: a hole keeps the depth of what is seen through it, and what
    // is cut out would be lit there after all.
    PipelineSpec known = mesh;
    known.depth_write = false;
    known.depth_op = VK_COMPARE_OP_EQUAL;

    PipelineSpec glass = mesh;
    glass.blend = Blend::Premultiplied;
    glass.depth_write = false;
    glass.pass = SCENE_GLASS;

    const uint32_t lit = SCENE_SPOT_SHADOWS | SCENE_RAYS | SCENE_BAKED_LIGHT | SCENE_REFLECTION_PROBES |
                         SCENE_WET | SCENE_HAZE | SCENE_MAPS | SCENE_TRIPLANAR | SCENE_ANTI_TILING | SCENE_AREA_LAMPS |
                         SCENE_PAINTED_SKY | SCENE_AIR | SCENE_PATTERN;
    r->pipe_depth = vk_create_scene_pipeline(r, depth, 0);
    r->pipe_holes = vk_create_scene_pipeline(r, holes, SCENE_MAPS | SCENE_TRIPLANAR | SCENE_ANTI_TILING | SCENE_PATTERN);
    r->pipe_known = vk_create_scene_pipeline(r, known, lit);
    r->pipe_mesh = vk_create_scene_pipeline(r, mesh, lit);
    r->pipe_glass = vk_create_scene_pipeline(r, glass, lit);
    r->pipe_sky = vk_create_scene_pipeline(r, sky, SCENE_PAINTED_SKY | SCENE_AIR);
    return r->pipe_depth && r->pipe_holes && r->pipe_known && r->pipe_mesh && r->pipe_glass && r->pipe_sky &&
           vk_build_pipeline(r, shadow, &r->pipe_shadow) && vk_build_pipeline(r, shadow_fading, &r->pipe_shadow_fading);
}

// instanced billboards, premultiplied alpha, depth tested but not depth
// writing, no culling (a billboard has no back)
bool build_particles(dai_renderer *r) {
    VkVertexInputBindingDescription bind{ 0, sizeof(dai_particle), VK_VERTEX_INPUT_RATE_INSTANCE };
    VkVertexInputAttributeDescription attr[7] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, position) },
        { 1, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, size) },
        { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, color) },
        { 3, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, alpha) },
        { 4, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, rotation) },
        { 5, 0, VK_FORMAT_R32_UINT,         offsetof(dai_particle, blend) },
        { 6, 0, VK_FORMAT_R32_UINT,         offsetof(dai_particle, frame) },
    };
    PipelineSpec s;
    s.vert = "particle.vert.spv"; s.frag = "particle.frag.spv";
    s.layout = r->layout;
    s.binds = &bind; s.bind_count = 1;
    s.attrs = attr; s.attr_count = 7;
    s.depth_write = false;
    s.blend = Blend::Premultiplied;
    s.color = r->hdr_format;
    r->pipe_particle = vk_create_scene_pipeline(r, s, 0);
    return r->pipe_particle != nullptr;
}

// screen space triangles, no depth at all
bool build_ui(dai_renderer *r) {
    struct UIVert { float x, y, u, v; uint32_t col; };
    VkVertexInputBindingDescription bind{ 0, sizeof(UIVert), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription attr[3] = {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 },
        { 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16 },
    };
    PipelineSpec s;
    s.vert = "ui.vert.spv"; s.frag = "ui.frag.spv";
    s.layout = r->layout;
    s.binds = &bind; s.bind_count = 1;
    s.attrs = attr; s.attr_count = 3;
    s.depth_test = s.depth_write = false;
    s.blend = Blend::Premultiplied;
    s.color = DAI_DISPLAY_FORMAT;
    r->pipe_ui = vk_create_scene_pipeline(r, s, 0);
    return r->pipe_ui != nullptr;
}

// line list, depth tested against the scene, no depth write. The vertex is a
// bare vec3.
bool build_lines(dai_renderer *r) {
    VkVertexInputBindingDescription bind{ 0, 12, VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription attr{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 };
    PipelineSpec s;
    s.vert = "lines.vert.spv"; s.frag = "lines.frag.spv";
    s.layout = r->layout;
    s.binds = &bind; s.bind_count = 1;
    s.attrs = &attr; s.attr_count = 1;
    s.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    s.depth_write = false;
    s.depth_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    s.blend = Blend::Premultiplied;
    s.color = DAI_DISPLAY_FORMAT;
    r->pipe_lines = vk_create_scene_pipeline(r, s, 0);
    return r->pipe_lines != nullptr;
}

} // namespace

bool vk_init_world_pipelines(dai_renderer *r) {
    return build_world(r) && build_particles(r) && build_ui(r) && build_lines(r);
}

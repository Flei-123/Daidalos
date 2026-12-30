// What the parts of one frame hand to each other.
#ifndef DAI_RHI_VULKAN_FRAME_HPP
#define DAI_RHI_VULKAN_FRAME_HPP

#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan.hpp"

#include <cmath>

// One instanced draw call: `count` instances of a mesh starting at `first` in
// the instance buffer.
struct DrawRange {
    uint32_t mesh, material, first, count;
    bool fading;        // its instances have a PatternShare (rhi_vulkan_lod.hpp)
    // of glass alone, see rhi_vulkan_glass.hpp
    bool bends = false;
    bool worn = false;
    bool blurs = false;     // some of it shows what is behind it blurred
    bool new_picture = false;
    VkRect2D area{};     // of the picture that it may touch
};

// src/rhi_vulkan_material.cpp. Has the surface holes, so that its fragments decide
// where it is?
bool vk_cut_out(const dai_renderer *r, const DrawRange &g);
// The ScenePassBits a material and its mesh need, for pipelines that read them.
uint32_t vk_material_bits(const dai_renderer *r, const DrawRange &g);
// Every set of them the loaded materials and meshes can ask of a pipeline of that kind.
std::vector<uint32_t> vk_material_looks(const dai_renderer *r, Looks kind);

// src/rhi_vulkan_frame.cpp. The ScenePassBits of the whole pass, without what rays add.
uint32_t vk_state_pass_bits(const dai_renderer *r);

// Views are numbered as in shaders/include/frame.glsl: cascades, lamps, rain.
struct LampEye {
    dai_vec3 at;
    float tan_half, lines;      // half the opening of its picture, and the texels along a side
};

struct ShadowSetup {
    float splits[DAI_SHADOW_CASCADES + 1];
    float sun_half[DAI_SHADOW_CASCADES];        // metres from the middle of a cascade to its side
    Mat4  viewproj[DAI_SHADOW_VIEWS];
    LampEye lamp_eye[DAI_LAMP_MAPS];
    uint32_t lamps;                             // how many views of lamps are used
    bool rain;                                  // the view from above is used
    bool smoke;                                 // there is any that throws a shadow
    Mat4 smoke_viewproj;
};

// What a view of the frame has room for. Without a box it takes everything.
struct ViewVolume {
    std::vector<Frustum> box;           // none or one
    bool sun = false;                   // a map of the sun: also what stands between the sun and the box
    struct Eye { Frustum sees; dai_vec3 at; };
    std::vector<Eye> eyes;              // for a map of the sun: only what shades something one of these sees; none = all
    float reach = INFINITY;             // and that is no farther from it, in metres
    float sun_dir[3] = {};
    bool holds(const dai_vec3 &at, float radius) const;
};

// What moved by itself since the last frame, once more, for motion blur.
struct MovingThings {
    std::vector<DrawRange> ranges;      // where they are; where they were lies `count` instances further on
    uint32_t count = 0;
};

struct DrawList {
    std::vector<DrawRange> shadow[DAI_SHADOW_VIEWS];   // what casts into each shadow view
    std::vector<DrawRange> color;    // what the camera sees
    MovingThings moving;             // of that
    std::vector<DrawRange> glass;    // likewise, the farthest first
    std::vector<DrawRange> mirror;   // what the water mirrors
    std::vector<DrawRange> mirror_glass;
    uint32_t casters = 0;            // instances that cast at all
    CasterTrace casts[DAI_SHADOW_VIEWS];                // tells the cache whether any moved
};

// src/rhi_vulkan_uniforms.cpp. The aspect of the rectangle the first view is
// drawn into.
float vk_view_aspect(const dai_renderer *r);
struct Reflection;
void vk_write_uniforms(dai_renderer *r, const ShadowSetup &shadow, uint32_t casters, const Reflection *mirror);

// src/rhi_vulkan_draw_list.cpp: cull, pick levels of detail, sort into the
// instance buffer.
// `mirror` is the reflected camera, null when nothing is mirrored.
bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                        const ShadowSetup &shadow, const Reflection *mirror, DrawList *out);

// src/rhi_vulkan_shadow.cpp
void vk_shadow_fit(const dai_renderer *r, float aspect, ShadowSetup *out);

// src/rhi_vulkan_lamp_shadow.cpp: picks the lights and tells the shader which
// map belongs to which.
void vk_lamp_shadow_fit(dai_renderer *r, const Mat4 &camera, ShadowSetup *out);

// src/rhi_vulkan_weather.cpp: looks down on the scene when it is wet.
void vk_rain_cover_fit(dai_renderer *r, ShadowSetup *out);

// src/rhi_vulkan_shadow_maps.cpp: records every layer that changed and returns
// how many those were. Layer i shows shadow view `first_view + i`.
uint32_t vk_shadow_maps_record(dai_renderer *r, ShadowMaps *maps, uint32_t first_view, uint32_t count,
                               DrawList &draws, const ShadowSetup &setup);

// Whether the frame being drawn is a picture the renderer takes for itself, for
// reflections or displays, between two frames of the host.
bool vk_picture_aside(const dai_renderer *r);

// What the host has set since the last frame, into the slot of this one.
bool vk_upload_host_state(dai_renderer *r);

// The last commands of a frame: the look, and the picture ready to be shown or read back.
void vk_finish_record(dai_renderer *r);

// Viewport and scissor of a world view. false = this view draws nothing.
bool vk_set_view_rect(dai_renderer *r, int view);
int  vk_view_count(const dai_renderer *r);
// The rectangle a world view is drawn into: x, y, width, height.
void vk_view_pixels(const dai_renderer *r, int view, float rect[4]);
void vk_set_full_viewport(VkCommandBuffer cb, uint32_t w, uint32_t h);

#endif

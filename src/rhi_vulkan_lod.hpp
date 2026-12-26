// Which level of detail stands for something, and how one gives way to the next.
//
// While one level takes over from another both are drawn, each in its share of a
// fine pattern (shaders/include/fade.glsl): together they cover every sample
// exactly once. The shares depend on the distance, never on time, so a film that
// jumps to a moment shows what playing up to it shows.
#ifndef DAI_RHI_VULKAN_LOD_HPP
#define DAI_RHI_VULKAN_LOD_HPP

#include "rhi_vulkan_frame.hpp"

// The part of the pattern something is drawn in, 0..1. What gets there in steps
// too fine for the flags counts as nothing or everything.
struct PatternShare {
    float from = 0, to = 1;
    bool nothing() const { return step(to) <= step(from); }
    // The parts of this one below and above `at`, itself 0..1.
    PatternShare below(float at) const { return { from, from + (to - from) * at }; }
    PatternShare above(float at) const { return { from + (to - from) * at, to }; }
    // For dai_render_instance::flags, whose upper half is the renderer's own.
    // 0 = in all of it.
    uint32_t flags() const { return from <= 0 && to >= 1 ? 0 : step(from) << 16 | step(to) << 24; }

private:
    static uint32_t step(float v) { return (uint32_t)lrintf(fminf(fmaxf(v, 0.0f), 1.0f) * 255.0f); }
};
const uint32_t HOST_FLAGS = 0xFFFFu;

struct LodPick {
    uint32_t level;         // the finer one, 0 = the mesh itself
    float    coarser;       // share of the one after it, 0 = not begun
};

// Decides the level of detail of many instances in one frame.
struct LodRule {
    explicit LodRule(const dai_renderer *r);                // for the camera
    // For the mirror of the water: the camera decides, for the lines that picture has.
    LodRule(const dai_renderer *r, const Reflection &mirror);
    // For the shadow map of a lamp. By its own eye, so the map stays as it is wherever
    // the camera goes, and one that a screen's view shares is not drawn twice.
    LodRule(const dai_renderer *r, const LampEye &lamp);
    // For a map of the sun that reaches `map_half` metres to each side. The camera decides,
    // but nothing is drawn finer than such a map can show.
    LodRule(const dai_renderer *r, float map_half, uint32_t map_lines);
    float distance(const dai_vec3 &at) const;
    float share(float radius, float distance) const;        // of the picture's half height
    float detail(float radius, float distance) const;       // the share that picks the level
    // Whether something of that size covers as much as one texel of the sun's map.
    bool leaves_a_mark(float radius) const { return radius >= texel_half_; }
    // Where the eye stands seen from there: radians around +Y from +Z, and the sine of its height.
    float bearing(const dai_vec3 &from) const;
    float rise(const dai_vec3 &from) const;
    // How far something of that share is on its way past `limit`: 0 = larger, 1 = smaller.
    float past(float limit, float share) const;
    LodPick pick(const MeshEntry &mesh, float share) const;

    float bias;

private:
    float eye_[3], ortho_, tan_half_;
    float map_half_ = 0, texel_half_ = 0;       // 0 = no map of the sun; map_half_ as for a full picture
};

// What an instance is drawn as: one mesh, or two that share the pattern.
struct LodMeshes {
    uint32_t     mesh[2];
    PatternShare share[2];
    uint32_t     count;
};
LodMeshes vk_select_lods(const dai_renderer *r, const LodRule &rule, const dai_render_instance &in);
// For what cannot show two: the one with the larger share.
uint32_t vk_select_lod(const dai_renderer *r, const dai_render_instance &in);

#endif

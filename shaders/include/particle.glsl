// What the stages of the particle pass agree on. Mirrors dai_particle_blend
// (include/dai_particles.h), src/particles/pictures.hpp and ParticlePush in
// src/rhi_vulkan_particles.cpp.

// Drawn over the finished scene, whose depth is a picture then, so what comes near a
// surface can fade. Otherwise (in mirrored views) the depth test does what it can.
layout(constant_id = 17) const bool OVER_SCENE = false;     // set per pipeline, see ScenePassBits

const uint ALPHA = 0u, ADD = 1u, FLAKE = 2u, SMOKE = 3u, FLAME = 4u;
const uint EFFECT = 5u;            // and above: drawn by a shader of the game

const vec2 PUFFS = vec2(4.0, 2.0);
const vec2 FLAMES = vec2(8.0, 6.0), FLAME_PIXELS = vec2(160.0, 224.0);
const float FLAME_PICTURES_PER_SECOND = 24.0, FLAME_FASTEST = 700.0;

layout(push_constant) uniform Push {
    vec4 atlas;     // columns, rows, 1 = there is one
    vec4 view;      // the rectangle of the camera, pixels
} P;

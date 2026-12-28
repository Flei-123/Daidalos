#version 450
#extension GL_GOOGLE_include_directive : require
// The water when waves move it: one square ring of points around the eye, see
// src/rhi_vulkan_sea.cpp. Towards its outer edge every second point slides onto its
// neighbour, so there it has the points of the coarser ring around it: no cracks, no pops.

layout(location = 0) in vec2 inPoint;       // 0..CELLS, whole

#include "include/frame.glsl"
#include "include/water.glsl"
#include "include/water_ground.glsl"
#include "include/sea.glsl"

layout(push_constant) uniform Level {
    vec2 corner;
    float cell;         // metres between points
} L;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec2 vRest;        // where the point is without waves

const float CELLS = 96.0;                   // kCells
const float SLIDE_BEGINS = 0.62, SLID = 0.94;       // of the way from the eye to the edge

void main() {
    vec2 away = abs(L.corner + inPoint * L.cell - F.cam_pos.xz) / (0.5 * CELLS * L.cell);
    float slid = clamp((max(away.x, away.y) - SLIDE_BEGINS) / (SLID - SLIDE_BEGINS), 0.0, 1.0);
    vec2 odd = fract(inPoint * 0.5) * 2.0;
    vRest = clamp(L.corner + (inPoint - odd * slid) * L.cell, W.extent.xy, W.extent.zw);
    vec3 moved = sea_moved(vRest, L.cell * (1.0 + slid)) * sea_strength(vRest);
    vWorld = vec3(vRest.x, W.surface.x, vRest.y) + moved;
    gl_Position = F.viewproj * vec4(vWorld, 1.0);
}

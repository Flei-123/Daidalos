#version 450
#extension GL_GOOGLE_include_directive : require
// One grid, instanced per quadtree node (CDLOD). Odd vertices slide onto their
// even neighbours as the distance approaches the node's range, so at the edge
// to the coarser level both sides have the same vertices: no cracks, no pops.

layout(location = 0) in vec2 inGrid;     // 0..kNodeQuads
layout(location = 1) in vec4 iNode;      // x, z = first sample, z = samples per quad, w = level

#include "include/frame.glsl"
#include "include/terrain.glsl"

layout(push_constant) uniform Push {
    vec4 eye;       // xyz = position the levels were chosen for, w = shadow cascade
    vec4 morph;     // x = morph start as a fraction, yzw unused
} P;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec2 vSample;

void main() {
    float last = T.range.z - 1.0;
    float step_size = iNode.z;
    vec2 pos = min(iNode.xy + inGrid * step_size, vec2(last));

    float range_here = T.range.w * exp2(iNode.w);
    float range_below = iNode.w > 0.5 ? range_here * 0.5 : 0.0;
    float start = mix(range_below, range_here, P.morph.x);
    float k = clamp((distance(P.eye.xyz, terrain_position(pos)) - start) / (range_here - start), 0.0, 1.0);
    vec2 odd = fract(inGrid * 0.5) * 2.0;
    pos = min(iNode.xy + (inGrid - odd * k) * step_size, vec2(last));

    vWorld = terrain_position(pos);
    vSample = pos;
    gl_Position = P.eye.w < 0.0 ? F.viewproj * vec4(vWorld, 1.0)
                                : shadow_view_matrix(int(P.eye.w + 0.5)) * vec4(vWorld, 1.0);
}

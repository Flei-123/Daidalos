#version 450
#extension GL_GOOGLE_include_directive : require

#include "include/frame.glsl"
#include "include/water.glsl"

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec2 vRest;        // where the point is without waves

void main() {
    // two triangles, counter clockwise seen from above
    const vec2 corner[6] = vec2[](vec2(0, 0), vec2(0, 1), vec2(1, 0), vec2(1, 0), vec2(0, 1), vec2(1, 1));
    vec2 p = mix(W.extent.xy, W.extent.zw, corner[gl_VertexIndex]);
    vRest = p;
    vWorld = vec3(p.x, W.surface.x, p.y);
    gl_Position = F.viewproj * vec4(vWorld, 1.0);
}

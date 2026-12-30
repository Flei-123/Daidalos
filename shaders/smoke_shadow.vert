#version 450
#extension GL_GOOGLE_include_directive : require
// The smoke among the particles as the sun sees it, for include/smoke_shadow.glsl.

layout(location = 0) in vec3  iPos;
layout(location = 1) in float iSize;
layout(location = 3) in float iAlpha;
layout(location = 5) in uint  iBlend;
layout(location = 8) in vec3  iAge;

#include "include/depth.glsl"
#include "include/frame.glsl"
#include "include/particle.glsl"

layout(location = 0) out vec2 vPlace;
layout(location = 1) flat out vec2 vThick;      // alpha, share of the way through all smoke

void main() {
    vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));
    vPlace = corners[gl_VertexIndex % 6];
    vec4 middle = F.smoke_viewproj * vec4(iPos, 1.0);
    vThick = vec2(min(iAlpha, 0.95) * (1.0 - iAge.x * iAge.x), NEAR_DEPTH - middle.z);      // 0 = nearest to the sun
    // the picture's axes in the world: its rows are as long as a metre is wide in it
    vec2 metre = vec2(length(vec3(F.smoke_viewproj[0].x, F.smoke_viewproj[1].x, F.smoke_viewproj[2].x)),
                      length(vec3(F.smoke_viewproj[0].y, F.smoke_viewproj[1].y, F.smoke_viewproj[2].y)));
    gl_Position = iBlend == SMOKE ? vec4(middle.xy + vPlace * metre * iSize * 0.5, 0.5, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}

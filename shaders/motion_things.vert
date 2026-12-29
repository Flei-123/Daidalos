#version 450
#extension GL_GOOGLE_include_directive : require
// What moves by itself, where it is and where it was in the last frame.

layout(location = 0) in vec3  inPos;
layout(location = 1) in float inCap;
layout(location = 2) in uvec4 inJoints;
layout(location = 3) in vec4  inWeights;

layout(location = 4) in vec3  nowPos;
layout(location = 5) in vec4  nowRot;
layout(location = 6) in vec3  nowScale;
layout(location = 7) in float nowParam;
layout(location = 8) in uvec3 nowSkin;      // first joint matrix, joint count, 1 + first weight of its face
layout(location = 9) in vec3  wasPos;
layout(location = 10) in vec4 wasRot;
layout(location = 11) in vec3 wasScale;
layout(location = 12) in float wasParam;
layout(location = 13) in uvec3 wasSkin;

#include "include/frame.glsl"

layout(location = 0) out vec4 vNow;
layout(location = 1) out vec4 vBefore;

// its depth is compared with what mesh.vert has drawn
invariant gl_Position;

#include "include/figure.glsl"

vec3 rotq(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

vec4 in_world(vec3 position, vec4 rotation, vec3 scale, float param, uvec3 skin) {
    vec3 local = posed_vertex(inPos, vec3(0.0), skin).position * scale + shaft(param);
    return vec4(rotq(rotation, local) + position, 1.0);
}

void main() {
    vec4 now = in_world(nowPos, nowRot, nowScale, nowParam, nowSkin);
    vNow = F.seen_now * now;
    vBefore = F.seen_before * in_world(wasPos, wasRot, wasScale, wasParam, wasSkin);
    gl_Position = F.viewproj * now;
}

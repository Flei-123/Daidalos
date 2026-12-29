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
layout(location = 8) in uvec2 nowSkin;      // x = first joint matrix, y = joint count
layout(location = 9) in vec3  wasPos;
layout(location = 10) in vec4 wasRot;
layout(location = 11) in vec3 wasScale;
layout(location = 12) in float wasParam;
layout(location = 13) in uvec2 wasSkin;

#include "include/frame.glsl"

layout(location = 0) out vec4 vNow;
layout(location = 1) out vec4 vBefore;

// its depth is compared with what mesh.vert has drawn
invariant gl_Position;

layout(set = 0, binding = 2) readonly buffer Joints { mat4 joint[]; } J;

mat4 skin_matrix(uvec2 skin) {
    if (skin.y == 0u) return mat4(1.0);
    float w = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (w <= 0.0001) return mat4(1.0);
    mat4 m = J.joint[skin.x + min(inJoints.x, skin.y - 1u)] * inWeights.x
           + J.joint[skin.x + min(inJoints.y, skin.y - 1u)] * inWeights.y
           + J.joint[skin.x + min(inJoints.z, skin.y - 1u)] * inWeights.z
           + J.joint[skin.x + min(inJoints.w, skin.y - 1u)] * inWeights.w;
    return m / w;
}

vec3 rotq(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

vec4 in_world(vec3 position, vec4 rotation, vec3 scale, float param, uvec2 skin) {
    vec3 posed = (skin_matrix(skin) * vec4(inPos, 1.0)).xyz;
    vec3 local = posed * scale + vec3(0.0, inCap * param, 0.0);
    return vec4(rotq(rotation, local) + position, 1.0);
}

void main() {
    vec4 now = in_world(nowPos, nowRot, nowScale, nowParam, nowSkin);
    vNow = F.seen_now * now;
    vBefore = F.seen_before * in_world(wasPos, wasRot, wasScale, wasParam, wasSkin);
    gl_Position = F.viewproj * now;
}

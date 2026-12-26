#version 450
#extension GL_GOOGLE_include_directive : require
// Camera facing billboards, six vertices per instance, no geometry buffer: a corner
// comes from gl_VertexIndex and the camera's axes from the frame uniforms. The light
// of the scene is worked out here, per corner: smoke has no detail that would need it
// per pixel, and many layers of it lie over each other.

layout(location = 0) in vec3  iPos;
layout(location = 1) in float iSize;
layout(location = 2) in vec3  iColor;
layout(location = 3) in float iAlpha;
layout(location = 4) in float iRot;
layout(location = 5) in uint  iBlend;
layout(location = 6) in uint  iFrame;
layout(location = 7) in vec4  iAxis;        // w = softness
layout(location = 8) in vec3  iAge;         // share of its life, seconds, seed

#define NOISE_PLACE vec2(gl_VertexIndex, gl_InstanceIndex)
#include "include/frame.glsl"
#include "include/particle.glsl"
#include "include/fog.glsl"
#include "include/smoke_shadow.glsl"
#include "include/particle_light.glsl"

layout(constant_id = 5) const bool HAZE = false;

layout(location = 0) out vec2 vPlace;               // -1..1 across the sprite
layout(location = 1) out vec4 vColor;
layout(location = 2) flat out uvec2 vKind;          // blend, atlas cell
layout(location = 3) flat out vec4 vAge;            // as iAge, w = softness
layout(location = 4) out vec4 vAir;                 // light the air adds, share it leaves
layout(location = 5) out vec3 vWorld;
layout(location = 6) out vec3 vLight[6];

const float SMOKE_ONWARDS = 0.3, FLAKE_ONWARDS = 0.55;
const float FLAME_SINKS = 0.12;     // share of a flame's height below the place it burns at

// A sprite that is drawn out along its axis reaches from a spark back over its way,
// and from what burns up through the flame.
void drawn_out(vec2 corner, vec3 to_eye, out vec3 middle, out vec3 offset) {
    float reach = length(iAxis.xyz);
    vec3 along = iAxis.xyz / reach;
    vec3 across = cross(along, to_eye);
    float seen = length(across);
    across = seen > 1e-3 ? across / seen : F.cam_right.xyz;
    vec3 up = normalize(cross(to_eye, across));
    middle = iBlend == FLAME ? iPos + along * reach * (0.5 - FLAME_SINKS) + up * iSize * (0.5 - FLAME_SINKS)
                             : iPos - iAxis.xyz * 0.5;
    offset = across * corner.x * iSize * 0.5 + (up * iSize + iAxis.xyz) * 0.5 * corner.y;
}

void main() {
    vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));
    vec2 q = corners[gl_VertexIndex % 6];
    vec3 to_eye = normalize(F.cam_pos.xyz - iPos);
    float s = sin(iRot), c = cos(iRot);
    vec3 right = F.cam_right.xyz * c + F.cam_up.xyz * s, up = F.cam_up.xyz * c - F.cam_right.xyz * s;
    vec3 middle = iPos, offset = (right * q.x + up * q.y) * (iSize * 0.5);
    if (dot(iAxis.xyz, iAxis.xyz) > 1e-8) drawn_out(q, to_eye, middle, offset);
    vWorld = middle + offset;
    gl_Position = F.viewproj * vec4(vWorld, 1.0);

    vPlace = q;
    vColor = vec4(iColor, iAlpha);
    vKind = uvec2(iBlend, iFrame);
    vAge = vec4(iAge, iAxis.w);
    vec3 begins = view_begins(vWorld), way = vWorld - begins;
    float metres = max(length(way), 1e-3);
    vAir = vec4(0.0, 0.0, 0.0, 1.0);
    if (HAZE) {
        Air air = air_between(begins, way / metres, metres);
        vAir = vec4(air.glow, air.clear);
    }
    // a cloud the eye is in would be one flat sheet right before it
    if (iBlend >= SMOKE) vColor.a *= smoothstep(0.1, 0.1 + iSize * 0.6, dot(iPos - F.cam_pos.xyz, cross(F.cam_up.xyz, F.cam_right.xyz)));

    for (int i = 0; i < 6; ++i) vLight[i] = vec3(0.0);
    if (iBlend != FLAKE && iBlend != SMOKE) return;
    // half way to the corner: the edge of a puff is nearly clear, its light would count too much
    vec3 at = iBlend == SMOKE ? middle + offset * 0.6 : iPos;
    vLight = light_on(at, iSize, mat3(right, up, to_eye), to_eye,
                      iBlend == SMOKE ? SMOKE_ONWARDS : FLAKE_ONWARDS).light;
}

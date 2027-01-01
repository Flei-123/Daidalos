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
layout(location = 9) in vec3  iVelocity;

#define NOISE_PLACE vec2(gl_VertexIndex, gl_InstanceIndex)
#include "include/frame.glsl"
#include "include/particle.glsl"
#include "include/fog.glsl"
#include "include/smoke_shadow.glsl"
#include "include/particle_light.glsl"
#include "include/motion.glsl"

layout(constant_id = 5) const bool HAZE = false;

layout(location = 0) out vec2 vPlace;               // -1..1 across the sprite
layout(location = 1) out vec4 vColor;
layout(location = 2) flat out uvec2 vKind;          // blend, atlas cell
layout(location = 3) flat out vec4 vAge;            // as iAge, w = softness
layout(location = 4) out vec4 vAir;                 // light the air adds, share it leaves
layout(location = 5) out vec3 vWorld;
// six names instead of an array: browsers pass only numbers and vectors on
layout(location = 6) out vec3 vLight0;
layout(location = 7) out vec3 vLight1;
layout(location = 8) out vec3 vLight2;
layout(location = 9) out vec3 vLight3;
layout(location = 10) out vec3 vLight4;
layout(location = 11) out vec3 vLight5;
layout(location = 12) flat out float vWay;          // half of what a dot comes while the shutter is open, in its radii

const float SMOKE_ONWARDS = 0.3, FLAKE_ONWARDS = 0.55;
const float FLAME_SINKS = 0.12;     // share of a flame's height below the place it burns at

const float NO_WAY = 0.05;

// A spark is as long as the way it goes in some moment. In the picture this way is also that
// of the camera, or the many frames of one would lay its lines side by side. A longer piece
// of it than from the last frame: a shaken camera swings to and fro.
vec3 axis_in_picture() {
    float speed = length(iVelocity);
    if (F.shutter.y <= 0.0 || iBlend == FLAME || speed < 1e-3) return iAxis.xyz;
    return iAxis.xyz + passed_by(iPos, F.seen_earlier) * F.shutter.z * (length(iAxis.xyz) / speed);
}

// A sprite that is drawn out along its axis reaches from a spark back over its way,
// and from what burns up through the flame.
void drawn_out(vec3 axis, vec2 corner, vec3 to_eye, out vec3 middle, out vec3 offset) {
    float reach = length(axis);
    vec3 along = axis / max(reach, 1e-4);       // a spark may keep up with the camera
    vec3 across = cross(along, to_eye);
    float seen = length(across);
    across = seen > 1e-3 ? across / seen : F.cam_right.xyz;
    vec3 up = normalize(cross(to_eye, across));
    middle = iBlend == FLAME ? iPos + along * reach * (0.5 - FLAME_SINKS) + up * iSize * (0.5 - FLAME_SINKS)
                             : iPos - axis * 0.5;
    offset = across * corner.x * iSize * 0.5 + (up * iSize + axis) * 0.5 * corner.y;
}

// A dot that moves: longer by its way, along which particle.frag spreads its light.
void on_its_way(vec3 to_eye, inout vec2 place, inout vec3 offset) {
    vec3 way = (iVelocity + passed_by(iPos, F.seen_before) * F.shutter.x) * F.shutter.y;
    way -= to_eye * dot(way, to_eye);
    float far = length(way);
    if (far <= NO_WAY * iSize || iSize <= 0.0) return;
    vWay = far / iSize;
    place.y *= 1.0 + vWay;
    offset = (cross(way / far, to_eye) * place.x + way / far * place.y) * (iSize * 0.5);
}

layout(location = 13) flat out vec4 vBall;

void pass_light(vec3 light[6]) {
    vLight0 = light[0]; vLight1 = light[1]; vLight2 = light[2];
    vLight3 = light[3]; vLight4 = light[4]; vLight5 = light[5];
}

void main() {
    vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));
    vec2 q = corners[gl_VertexIndex % 6];
    vec3 to_eye = normalize(F.cam_pos.xyz - iPos);
    float s = sin(iRot), c = cos(iRot);
    vec3 right = F.cam_right.xyz * c + F.cam_up.xyz * s, up = F.cam_up.xyz * c - F.cam_right.xyz * s;
    vec3 middle = iPos, offset = (right * q.x + up * q.y) * (iSize * 0.5);
    bool is_dot = iBlend == FLAKE || (iBlend < FLAKE && P.atlas.z < 0.5);
    vWay = 0.0;
    if (dot(iAxis.xyz, iAxis.xyz) > 1e-8) drawn_out(axis_in_picture(), q, to_eye, middle, offset);
    else if (is_dot && F.shutter.y > 0.0) on_its_way(to_eye, q, offset);
    vWorld = middle + offset;
    gl_Position = F.viewproj * vec4(vWorld, 1.0);
    vBall = vec4(middle, iSize * 0.5);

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

    pass_light(vec3[6](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0)));
    if (iBlend != FLAKE && iBlend != SMOKE && iBlend < EFFECT) return;
    // half way to the corner: the edge of a puff is nearly clear, its light would count too much
    vec3 at = iBlend == SMOKE ? middle + offset * 0.6 : iPos;      // an effect: like a flake, its middle
    pass_light(light_on(at, iSize, mat3(right, up, to_eye), to_eye,
                        iBlend == SMOKE ? SMOKE_ONWARDS : FLAKE_ONWARDS).light);
}

#version 450
#extension GL_GOOGLE_include_directive : require
// One particle, premultiplied alpha: what only glows has none, so it is added to what
// is behind it. One pipeline does all kinds, and they need no sorting among themselves.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/particle.glsl"

layout(location = 0) in vec2 vPlace;
layout(location = 1) in vec4 vColor;
layout(location = 2) flat in uvec2 vKind;
layout(location = 3) flat in vec4 vAge;
layout(location = 4) in vec4 vAir;
layout(location = 5) in vec3 vWorld;
layout(location = 6) in vec3 vLight0;
layout(location = 7) in vec3 vLight1;
layout(location = 8) in vec3 vLight2;
layout(location = 9) in vec3 vLight3;
layout(location = 10) in vec3 vLight4;
layout(location = 11) in vec3 vLight5;
layout(location = 12) flat in float vWay;

layout(set = 1, binding = 0) uniform sampler2D uAtlas;
layout(set = 1, binding = 1) uniform sampler2D uNearSides;
layout(set = 1, binding = 2) uniform sampler2D uFarSides;
layout(set = 1, binding = 3) uniform sampler2D uFlames;
layout(set = 1, binding = 4) uniform sampler2D uSceneDepth;

layout(location = 0) out vec4 outColor;

const float SOOTY = 0.95;           // how much a flame hides of what is behind it

// Share of the particle that is left in front of the scene.
float in_front() {
    if (!OVER_SCENE) return 1.0;
    float depth = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
    vec3 forward = cross(F.cam_up.xyz, F.cam_right.xyz);
    float room = dot(world_at(gl_FragCoord.xy, depth, P.view) - vWorld, forward);
    if (room <= 0.0) return 0.0;
    return vAge.w > 0.0 ? smoothstep(0.0, 1.0, room / vAge.w) : 1.0;
}

vec2 cell_of(vec2 grid, float number, vec2 place) {
    float n = floor(number);
    return (vec2(mod(n, grid.x), floor(n / grid.x)) + clamp(place, 0.004, 0.996)) / grid;
}

// The sum of (room - y * y)^2 from the middle of a dot to `y`.
float until(float y, float room) {
    float edge = sqrt(room);
    y = clamp(y, -edge, edge);
    return y * (room * room - y * y * (room * 2.0 / 3.0 - y * y * 0.2));
}

// A dot, or on its way the mean of all that passes over this place.
float dot_shape() {
    float room = 1.0 - vPlace.x * vPlace.x;
    if (room <= 0.0) return 0.0;
    if (vWay > 0.0) return (until(vPlace.y + vWay, room) - until(vPlace.y - vWay, room)) / (2.0 * vWay);
    float left = max(room - vPlace.y * vPlace.y, 0.0);
    return left * left;
}

vec4 sprite() {
    if (P.atlas.z < 0.5) return vec4(vColor.rgb, dot_shape());
    // row major, the first row at v = 0
    vec2 offset = vec2(mod(float(vKind.y), P.atlas.x), floor(float(vKind.y) / P.atlas.x));
    vec4 t = texture(uAtlas, ((vPlace * 0.5 + 0.5) + offset) / P.atlas.xy);
    return vec4(vColor.rgb * t.rgb, t.a);
}

vec4 flake() {
    vec3 light = vec3(0.0);
    light += vLight0 + vLight1 + vLight2 + vLight3 + vLight4 + vLight5;
    return vec4(vColor.rgb * light, min(dot_shape() * 2.0, 1.0));
}

vec4 smoke() {
    vec2 uv = cell_of(PUFFS, vAge.z * PUFFS.x * PUFFS.y, vPlace * 0.5 + 0.5);
    vec4 near = texture(uNearSides, uv), far = texture(uFarSides, uv);
    vec3 light = vLight0 * near.r + vLight1 * near.g + vLight2 * near.b
               + vLight3 * far.r + vLight4 * far.g + vLight5 * far.b;
    // it comes apart where the noise is lowest, not everywhere at once
    float frayed = smoothstep(vAge.x * 0.75 - 0.10, vAge.x * 0.75 + 0.10, far.a);
    return vec4(vColor.rgb * light, near.a * frayed);
}

// Soot that glows: red where the skin of the flame is seen flat, yellow where it folds.
vec3 glow_of(float light) {
    return mix(vec3(1.0, 0.10, 0.008), vec3(1.0, 0.36, 0.05), min(light * 1.1, 1.0)) * pow(light, 1.4) * 2.0;
}

vec4 flame_picture(float number, vec2 place) {
    return texture(uFlames, cell_of(FLAMES, mod(number, FLAMES.x * FLAMES.y), place));
}

// Light and gas between two pictures. What burns goes its way from one to the next, or
// every tongue would be seen twice.
vec2 burning_at(float now, vec2 place) {
    vec2 way = (flame_picture(now, place).ba * 2.0 - 1.0) * FLAME_FASTEST / (FLAME_PICTURES_PER_SECOND * FLAME_PIXELS);
    float gone = fract(now);
    return mix(flame_picture(now, place - way * gone).rg, flame_picture(now + 1.0, place + way * (1.0 - gone)).rg, gone);
}

vec4 flame(out float cover) {
    vec2 place = vPlace * 0.5 + 0.5;
    if (fract(vAge.z * 7.0) < 0.5) place.x = 1.0 - place.x;
    vec2 burning = burning_at(vAge.z * FLAMES.x * FLAMES.y + vAge.y * FLAME_PICTURES_PER_SECOND, place);
    float burnt = (1.0 - vColor.a) * 0.4;       // it goes out from its thin parts on
    cover = SOOTY * smoothstep(burnt, burnt + 0.10, burning.g);
    return vec4(vColor.rgb * glow_of(burning.r * smoothstep(burnt, burnt + 0.06, burning.g)), 1.0);
}

void main() {
    float shown = clamp(vColor.a, 0.0, 1.0) * in_front();
    if (shown <= 0.0) discard;
    float cover = vKind.x == ADD ? 0.0 : 1.0;
    vec4 looks = vKind.x == SMOKE ? smoke() : vKind.x == FLAME ? flame(cover) : vKind.x == FLAKE ? flake() : sprite();
    float a = shown * looks.a;
    if (a < 0.002) discard;
    // the air in front takes its share of the light, and adds its own where something hides what is behind
    outColor = vec4((looks.rgb * vAir.a + vAir.rgb * cover) * a, a * cover);
}

#version 450
#extension GL_GOOGLE_include_directive : require
// Edge smoothing on one tone mapped picture, before lines and UI are drawn: FXAA
// blends along edges found by contrast. Also the first picture of a history
// (temporal.frag), which has nothing to average yet.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uPicture;
layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = 1 when the next frame averages with this one
} P;

layout(location = 0) out vec4 outColor;     // a = see include/history.glsl

#include "include/history.glsl"

const float CONTRAST_FLOOR = 1.0 / 32.0;
const float CONTRAST_SHARE = 1.0 / 8.0;
const float LONGEST_BLEND = 8.0;    // pixels

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 picture(vec2 pixel) {
    return texture(uPicture, inside_view(pixel, P.view) / vec2(textureSize(uPicture, 0))).rgb;
}

vec3 smoothed(vec2 at) {
    vec3 centre = picture(at);
    float l = luma(centre);
    float lnw = luma(picture(at + vec2(-1, -1))), lne = luma(picture(at + vec2(1, -1)));
    float lsw = luma(picture(at + vec2(-1, 1))), lse = luma(picture(at + vec2(1, 1)));
    float darkest = min(l, min(min(lnw, lne), min(lsw, lse)));
    float brightest = max(l, max(max(lnw, lne), max(lsw, lse)));
    if (brightest - darkest < max(CONTRAST_FLOOR, brightest * CONTRAST_SHARE)) return centre;

    vec2 dir = vec2((lsw + lse) - (lnw + lne), (lnw + lsw) - (lne + lse));
    float damping = max((lnw + lne + lsw + lse) / 32.0, 1.0 / 128.0);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + damping), -LONGEST_BLEND, LONGEST_BLEND);
    vec3 narrow = 0.5 * (picture(at + dir * (1.0 / 3.0 - 0.5)) + picture(at + dir * (2.0 / 3.0 - 0.5)));
    vec3 wide = narrow * 0.5 + 0.25 * (picture(at - dir * 0.5) + picture(at + dir * 0.5));
    float lw = luma(wide);
    return lw < darkest || lw > brightest ? narrow : wide;
}

void main() {
    vec2 at = gl_FragCoord.xy;
    vec3 nearest;
    outColor = vec4(smoothed(at), P.settings.x > 0.0 ? standing_here(uDepth, at, P.view, nearest) : 0.0);
}

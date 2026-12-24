#version 450
#extension GL_GOOGLE_include_directive : require
// Edge smoothing on the tone mapped scene, before lines and UI are drawn.
//
// FXAA blends along edges found by contrast. On top of it the previous frames
// are averaged while the camera rests: the projection is then shifted by a
// fraction of a pixel per frame (src/rhi_vulkan_antialias.cpp), which adds up
// to supersampling. There are no motion vectors, so a moving camera gets no
// history at all rather than a smeared one, and neither does a pixel in which
// something else stands than in the frame before.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uPicture;
layout(set = 1, binding = 1) uniform sampler2D uHistory;     // a = distance of what it shows
layout(set = 1, binding = 2) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = weight of the history, y = 1 when pictures are averaged
} P;

layout(location = 0) out vec4 outColor;

const float CONTRAST_FLOOR = 1.0 / 32.0;
const float CONTRAST_SHARE = 1.0 / 8.0;
const float LONGEST_BLEND = 8.0;    // pixels

const float MOVED = 0.01;           // share of the distance

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 picture(vec2 pixel) {
    vec2 inside = clamp(pixel, P.view.xy + 0.5, P.view.xy + P.view.zw - 0.5);
    return texture(uPicture, inside / vec2(textureSize(uPicture, 0))).rgb;
}

float distance_at(vec2 pixel) {
    vec2 inside = clamp(pixel, P.view.xy + 0.5, P.view.xy + P.view.zw - 0.5);
    return length(world_at(inside, texelFetch(uDepth, ivec2(inside), 0).r, P.view) - F.cam_pos.xyz);
}

// Whether the last picture showed the same thing here. The shifted camera sees
// the neighbours too, so their distances count as the same.
bool still_there(vec2 at, float here, float before) {
    float nearest = here, farthest = here;
    for (int i = 0; i < 9; ++i) {
        float d = distance_at(at + vec2(i % 3 - 1, i / 3 - 1));
        nearest = min(nearest, d);
        farthest = max(farthest, d);
    }
    return before > nearest * (1.0 - MOVED) && before < farthest * (1.0 + MOVED);
}

void main() {
    vec2 at = gl_FragCoord.xy;
    vec3 centre = picture(at);
    vec3 nw = picture(at + vec2(-1, -1)), ne = picture(at + vec2(1, -1));
    vec3 sw = picture(at + vec2(-1, 1)), se = picture(at + vec2(1, 1));
    float l = luma(centre), lnw = luma(nw), lne = luma(ne), lsw = luma(sw), lse = luma(se);
    float darkest = min(l, min(min(lnw, lne), min(lsw, lse)));
    float brightest = max(l, max(max(lnw, lne), max(lsw, lse)));

    vec3 color = centre;
    if (brightest - darkest >= max(CONTRAST_FLOOR, brightest * CONTRAST_SHARE)) {
        vec2 dir = vec2((lsw + lse) - (lnw + lne), (lnw + lsw) - (lne + lse));
        float damping = max((lnw + lne + lsw + lse) / 32.0, 1.0 / 128.0);
        dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + damping), -LONGEST_BLEND, LONGEST_BLEND);
        vec3 narrow = 0.5 * (picture(at + dir * (1.0 / 3.0 - 0.5)) + picture(at + dir * (2.0 / 3.0 - 0.5)));
        vec3 wide = narrow * 0.5 + 0.25 * (picture(at - dir * 0.5) + picture(at + dir * 0.5));
        float lw = luma(wide);
        color = lw < darkest || lw > brightest ? narrow : wide;
    }
    float here = P.settings.y > 0.0 ? distance_at(at) : 0.0;
    vec4 last = P.settings.x > 0.0 ? texelFetch(uHistory, ivec2(at), 0) : vec4(0.0);
    if (P.settings.x > 0.0 && still_there(at, here, last.a)) {
        // light and patterns may still move: stay within what is there now
        vec3 low = min(centre, min(min(nw, ne), min(sw, se)));
        vec3 high = max(centre, max(max(nw, ne), max(sw, se)));
        vec3 history = clamp(last.rgb, low, high);
        color = mix(color, history, P.settings.x);
    }
    outColor = vec4(color, here);
}

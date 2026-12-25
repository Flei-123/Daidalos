#version 450
#extension GL_GOOGLE_include_directive : require
// Smooths edges, textures and noise by averaging frames, before lines and UI are
// drawn. The camera is shifted by a fraction of a pixel per frame
// (src/rhi_vulkan_antialias.cpp), so every frame adds other samples; the last
// result is fetched from where the surface was one frame ago. (After B. Karis,
// "High Quality Temporal Supersampling".)
//
// Moving objects have no motion vectors: their old colours are cut back to what
// the neighbourhood shows now, and dropped where something has left.
//
// The pictures come after tone mapping, where edges average best. Rays are
// another matter: a surface that half of them find bright is half as bright, and
// the mean of the display colours would show it much darker than that.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/tone_curve.glsl"

layout(set = 1, binding = 0) uniform sampler2D uPicture;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 1, binding = 2) uniform sampler2D uHistory;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = weight of this frame, yz = shift of its camera in pixels,
                     // w = 1 when there may be drops or sparks
} P;

layout(location = 0) out vec4 outColor;     // a = see include/history.glsl

#include "include/history.glsl"

const float CLIP_SIGMA = 1.25;      // how far old colours may be off the neighbourhood
const float SAMPLE_FALLOFF = 2.29;  // a gaussian about as wide as a pixel
const float GONE = 0.02;            // share by which something was nearer
// A line thinner than a pixel is missed by some of the shifted frames. Cutting
// its colour back completely in each of them would break it into dashes.
const float KEPT_IN_PLACE = 0.75;
const float SPARK_WEIGHT = 0.8;     // of a frame that shows one
const float DULL = 0.005, GLARING = 0.03;   // how much brighter than anything before

bool averages_light() { return F.rays.x > 0.0; }
vec3 to_average(vec3 shown) { return averages_light() ? light_of_display(shown) : shown; }
vec3 to_display(vec3 averaged) { return averages_light() ? display_of_light(averaged) : averaged; }

struct Neighbourhood { vec3 now, low, high; };      // YCoCg

vec3 to_ycocg(vec3 c) {
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25)));
}

vec3 from_ycocg(vec3 c) {
    float t = c.x - c.z;
    return vec3(t + c.y, c.x + c.z, t - c.y);
}

Neighbourhood look_around(vec2 at) {
    Neighbourhood n = Neighbourhood(vec3(0.0), vec3(1e3), vec3(-1e3));
    vec3 sum = vec3(0.0), squares = vec3(0.0);
    float weights = 0.0;
    for (int i = 0; i < 9; ++i) {
        vec2 step = vec2(i % 3 - 1, i / 3 - 1);
        vec3 c = to_ycocg(to_average(texelFetch(uPicture, ivec2(inside_view(at + step, P.view)), 0).rgb));
        sum += c; squares += c * c;
        n.low = min(n.low, c); n.high = max(n.high, c);
        vec2 off = step - P.settings.yz;        // from the shifted sample to the middle of this pixel
        float w = exp(-SAMPLE_FALLOFF * dot(off, off));
        n.now += c * w; weights += w;
    }
    n.now /= weights;
    vec3 mean = sum / 9.0, sigma = sqrt(max(squares / 9.0 - mean * mean, 0.0)) * CLIP_SIGMA;
    n.low = max(n.low, mean - sigma);
    n.high = min(n.high, mean + sigma);
    return n;
}

vec3 history(vec2 pixel) {
    return texture(uHistory, inside_view(pixel, P.view) / vec2(textureSize(uHistory, 0))).rgb;
}

// Catmull-Rom in five bilinear taps: one plain fetch between pixels would blur
// the history a little more every frame.
vec3 sharp_history(vec2 at) {
    vec2 centre = floor(at - 0.5) + 0.5, f = at - centre;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
    vec2 t0 = centre - 1.0, t12 = centre + w2 / w12, t3 = centre + 2.0;
    vec4 sum = vec4(history(t12), 1.0) * w12.x * w12.y
             + vec4(history(vec2(t12.x, t0.y)), 1.0) * w12.x * w0.y + vec4(history(vec2(t0.x, t12.y)), 1.0) * w0.x * w12.y
             + vec4(history(vec2(t3.x, t12.y)), 1.0) * w3.x * w12.y + vec4(history(vec2(t12.x, t3.y)), 1.0) * w12.x * w3.y;
    return clamp(sum.rgb / sum.a, 0.0, 1.0);
}

// Rain and sparks are gone from their place in the next frame, and an average
// would swallow them. What tells them from an edge that the shifted camera sees
// a little differently: nothing around here was as bright before.
float weight_of_now(float now, vec2 from) {
    if (P.settings.w <= 0.0) return P.settings.x;
    float known = 0.0;
    for (int i = 0; i < 4; ++i)
        known = max(known, to_ycocg(history(from + vec2(i & 1, i >> 1) * 2.0 - 1.0)).x);
    return max(P.settings.x, SPARK_WEIGHT * smoothstep(DULL, GLARING, now - known));
}

// 1 where the last frame saw the same surface with nothing in front of it that
// has left since; all of them as in include/history.glsl.
float same_place(float stood, float here, float expected) {
    if (stood < 0.0 && here > 0.0) return 0.0;
    return 1.0 - smoothstep(0.01, 0.03, abs(abs(stood) - expected) / expected);
}

bool in_view(vec2 pixel) {
    return all(greaterThanEqual(pixel, P.view.xy)) && all(lessThan(pixel, P.view.xy + P.view.zw));
}

void main() {
    vec2 at = gl_FragCoord.xy;
    Neighbourhood n = look_around(at);
    // The nearest surface decides where the pixel came from, so the edge of an
    // object moves with the object and not with the wall behind it.
    vec3 nearest;
    float here = standing_here(uDepth, at, P.view, nearest);
    vec4 before = F.reproject * vec4(ndc_of_pixel(nearest.xy, P.view), nearest.z, 1.0);
    before.xyz /= before.w;
    vec2 from = at + pixel_of_ndc(before.xy, P.view) - nearest.xy;
    vec3 now = to_display(from_ycocg(n.now));
    outColor = vec4(now, here);
    if (!in_view(from)) return;
    float stood = texelFetch(uHistory, ivec2(from), 0).a;
    float moved = (1.0 - before.z) / max(1.0 - nearest.z, ALMOST_NOTHING);     // how much nearer it was then
    if (abs(stood) > (1.0 - nearest.z) * moved * (1.0 + GONE) + 2.0 * ALMOST_NOTHING) return;

    vec3 kept = to_ycocg(to_average(sharp_history(from))), old = clamp(kept, n.low, n.high);
    old = mix(old, kept, KEPT_IN_PLACE * same_place(stood, here, max(abs(here) * moved, ALMOST_NOTHING)));
    // weighting by brightness keeps a single glaring sample from flickering, but
    // darkens what is bright in some samples only
    float dimmed = averages_light() ? 0.0 : 1.0;
    float weight = weight_of_now(to_ycocg(now).x, from);
    float w_now = weight / (1.0 + dimmed * n.now.x), w_old = (1.0 - weight) / (1.0 + dimmed * old.x);
    outColor.rgb = to_display(from_ycocg((n.now * w_now + old * w_old) / (w_now + w_old)));
}

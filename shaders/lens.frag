#version 450
#extension GL_GOOGLE_include_directive : require
// What the eye or lens does to the light before it is recorded: blur behind the
// focus, and colour vision failing in the dark. Linear light, before tone
// mapping, so a lamp out of focus becomes a bright disc instead of a grey one.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = blur radius in pixels of what is infinitely far, y = focus distance,
                     // z = metres until that blur is reached, 0 = as a real lens does it, w = night vision
    vec4 light;      // x = exposure, y = which of the noise patterns to use
} P;

layout(location = 0) out vec4 outColor;

const float NEAREST = 4.0;      // the most that something near is blurred, in blurs of what is infinitely far

struct Seen { float ahead, blur; };     // metres along the view, radius in pixels

Seen seen_at(ivec2 pixel) {
    float depth = texelFetch(uDepth, pixel, 0).r;
    if (depth >= SKY_DEPTH) return Seen(1e9, P.settings.x);
    vec3 from_eye = world_at(vec2(pixel) + 0.5, depth, P.view) - F.cam_pos.xyz;
    float ahead = max(dot(from_eye, cross(F.cam_up.xyz, F.cam_right.xyz)), 1e-3);
    // a real lens is sharp in one plane, and before it things blur faster than behind it
    float share = P.settings.z > 0.0 ? clamp((length(from_eye) - P.settings.y) / P.settings.z, 0.0, 1.0)
                                     : min(abs(1.0 - P.settings.y / ahead), NEAREST);
    return Seen(ahead, share * P.settings.x);
}

float covers(float blur, float reach) { return clamp(blur - reach + 1.0, 0.0, 1.0); }

vec2 on_disc(int i, int count, float turn) {
    float angle = turn + float(i) * 2.39996323;
    return vec2(cos(angle), sin(angle)) * sqrt((float(i) + 0.5) / float(count));
}

ivec2 pixel_beside(ivec2 centre, vec2 aside) {
    return clamp(centre + ivec2(round(aside)), ivec2(P.view.xy), ivec2(P.view.xy + P.view.zw) - 1);
}

// The blur of something near also lies over what is sharp behind it.
float widest_blur(ivec2 centre, Seen here, float turn) {
    const int LOOKS = 8;
    float widest = here.blur;
    if (P.settings.z > 0.0) return widest;
    for (int i = 0; i < LOOKS; ++i) {
        vec2 aside = on_disc(i, LOOKS, turn) * NEAREST * P.settings.x;
        Seen there = seen_at(pixel_beside(centre, aside));
        if (there.ahead < here.ahead && there.blur >= length(aside)) widest = max(widest, there.blur);
    }
    return widest;
}

vec3 out_of_focus(ivec2 centre) {
    const int TAPS = 20;
    vec3 own = texelFetch(uScene, centre, 0).rgb;
    float turn = interleaved_noise(vec2(centre) + NOISE_PER_PICTURE * P.light.y) * 6.2831853;
    Seen here = seen_at(centre);
    float radius = widest_blur(centre, here, turn);
    if (radius < 0.5) return own;
    vec3 sum = own;
    float weights = 1.0;
    for (int i = 0; i < TAPS; ++i) {
        vec2 aside = on_disc(i, TAPS, turn) * radius;
        ivec2 pixel = pixel_beside(centre, aside);
        Seen there = seen_at(pixel);
        // What lies in front spreads by its own blur, so nothing sharp smears into what is
        // behind it; what lies behind shows as far as this pixel is blurred itself.
        float open = covers(here.blur, length(aside));
        float weight = there.ahead < here.ahead ? covers(there.blur, length(aside)) : open;
        float rest = min(1.0 - weight, 1.0 - open);
        sum += texelFetch(uScene, pixel, 0).rgb * weight + own * rest;
        weights += weight + rest;
    }
    return sum / weights;
}

// Purkinje shift: rods take over in the dark. They see no colour and are most
// sensitive to blue green.
vec3 dark_adapted(vec3 color, float amount) {
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    float rods = amount * (1.0 - smoothstep(0.0, 0.22, luma * P.light.x));
    return mix(color, luma * vec3(0.78, 0.94, 1.30), rods * 0.85);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = P.settings.x > 0.0 ? out_of_focus(pixel) : texelFetch(uScene, pixel, 0).rgb;
    if (P.settings.w > 0.0) color = dark_adapted(color, P.settings.w);
    outColor = vec4(color, 1.0);
}

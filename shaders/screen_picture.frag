#version 450
#extension GL_GOOGLE_include_directive : require
// A finished picture onto a display (src/rhi_vulkan_side_view.cpp): what the screen
// makes of it, then the scene light that comes out as exactly that colour again.

#include "include/noise.glsl"
#include "include/tone_curve.glsl"

layout(set = 0, binding = 0) uniform sampler2D uPicture;

layout(push_constant) uniform Push {
    vec4 used;          // x, y: share of the texture the picture fills; z, w: its size in pixels
    vec2 size;          // of the display, pixels
    float white;        // what the brightest comes out as
    float white_light;  // and its light, which the material multiplies with again
    float brightness;
    float tube;
    float seconds;
    float curve;        // dai_tone_curve
} P;

layout(location = 0) out vec4 outColor;

const float BULGE = 0.035;          // how far the glass pulls the corners in
const float LINES = 240.0;          // more than a tube has cannot be told apart
const float SMEAR = 0.0022;         // of the width, by which colour runs behind brightness
const float HUM_HERTZ = 0.31, HUM = 0.045;

vec3 picture(vec2 at) {
    vec2 rim = 0.5 / P.used.zw;
    return texture(uPicture, clamp(at, rim, 1.0 - rim) * P.used.xy).rgb;
}

vec2 behind_glass(vec2 at) {
    vec2 c = at * 2.0 - 1.0;
    return (c * (1.0 + BULGE * P.tube * c.yx * c.yx)) * 0.5 + 0.5;
}

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// Brightness is sharp, colour arrives late and wide.
vec3 received(vec2 at) {
    vec3 sharp = picture(at);
    vec3 wide = (picture(at + vec2(-3.0 * SMEAR, 0.0)) + picture(at + vec2(-1.5 * SMEAR, 0.0)) + sharp +
                 picture(at + vec2(SMEAR, 0.0))) * 0.25;
    return mix(sharp, wide + (luma(sharp) - luma(wide)) * 1.15, P.tube);
}

// Three stripes of phosphor beside each other, lines of the beam above each other. Only
// as strong as the display has pixels for them, or they would turn into moire.
vec3 phosphor(vec2 at, vec3 c) {
    float lines = min(LINES, P.used.w), per_line = P.size.y / lines;
    float beam = 0.5 + 0.5 * cos(at.y * lines * 6.2831853);
    float bright = luma(c);
    float dark = mix(0.55, 0.2, bright) * smoothstep(1.5, 3.0, per_line);
    // red, green, blue and the gap: four, so that halving the picture evens them out
    float stripe = mod(floor(at.x * P.size.x), 4.0);
    vec3 mask = mix(vec3(1.0), vec3(stripe < 0.5, stripe > 0.5 && stripe < 1.5, stripe > 1.5 && stripe < 2.5) * 2.4 + 0.4,
                    0.35 * smoothstep(2.0, 3.0, per_line));
    return c * (1.0 - dark * beam) * mask * (1.0 + dark * 0.5);
}

vec3 tube(vec2 uv) {
    vec2 at = behind_glass(uv);
    vec3 c = phosphor(at, received(at));
    c *= 1.0 + HUM * sin((at.y + P.seconds * HUM_HERTZ) * 6.2831853);
    vec2 grain = floor(at * vec2(P.used.z, min(LINES, P.used.w))) + floor(P.seconds * 30.0) * vec2(17.0, 59.0);
    c += (interleaved_noise(grain) - 0.5) * 0.05;
    vec2 room = clamp(at * (1.0 - at), 0.0, 0.25) * 4.0;
    c *= 0.55 + 0.45 * pow(room.x * room.y, 0.22);
    vec2 off = abs(at * 2.0 - 1.0);
    vec2 past = smoothstep(vec2(0.985), vec2(1.0), off);        // the dark rim of the glass
    return max(c, 0.0) * (1.0 - max(past.x, past.y));
}

void main() {
    vec2 uv = gl_FragCoord.xy / P.size;
    vec3 shown = P.tube > 0.0 ? mix(picture(uv), tube(uv), min(P.tube * 4.0, 1.0)) : picture(uv);
    shown = clamp(shown * P.brightness, 0.0, 1.0) * P.white;
    vec3 light = P.curve > 1.5 ? neutral_light_of_display(shown) : light_of_display(shown);
    outColor = vec4(light / P.white_light, 1.0);
}

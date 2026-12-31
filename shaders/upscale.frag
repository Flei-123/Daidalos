#version 450
// The finished scene, drawn with fewer pixels than the picture has, at the size of the
// picture (src/rhi_vulkan_resolution.cpp). A filter of twelve points that lies along edges
// instead of across them, so a slanted railing stays a line and does not become a stair; the
// idea is that of AMD's FidelityFX Super Resolution 1.

layout(set = 0, binding = 0) uniform sampler2D uPicture;

layout(push_constant) uniform Push {
    vec2 step;          // pixels of the scene from one pixel of the picture to the next
} P;

layout(location = 0) out vec4 outColor;

const float DETAIL = 0.6;           // how much of what a plain magnifier would lose is added again
const float EDGE_LOBE = 0.21;       // the filter's negative part along a clear edge, 0.5 = without one

struct Grain { vec2 along; float clear; };      // which way brightness climbs, and how much like an edge

float brightness(vec3 c) { return c.g + 0.5 * (c.r + c.b); }

vec3 point(ivec2 at) { return texelFetch(uPicture, clamp(at, ivec2(0), textureSize(uPicture, 0) - 1), 0).rgb; }

float edge(float before, float here, float after) {
    float sharpest = max(abs(after - here), abs(here - before));
    float straight = clamp(abs(after - before) / max(sharpest, 1e-5), 0.0, 1.0);
    return straight * straight;
}

void feel(inout Grain g, float share, float up, float left, float here, float right, float down) {
    g.along += share * vec2(right - left, down - up);
    g.clear += share * (edge(left, here, right) + edge(up, here, down));
}

float weight(vec2 away, vec2 along, vec2 stretch, float lobe) {
    vec2 turned = vec2(dot(away, along), dot(away, vec2(-along.y, along.x))) * stretch;
    float d2 = min(dot(turned, turned), 1.0 / lobe);
    float window = lobe * d2 - 1.0, base = 0.4 * d2 - 1.0;
    return (1.5625 * base * base - 0.5625) * window * window;
}

void main() {
    vec2 at = gl_FragCoord.xy * P.step - 0.5, part = fract(at);
    ivec2 first = ivec2(floor(at));
    const ivec2 PLACES[12] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(0, 1), ivec2(1, 1), ivec2(0, -1), ivec2(1, -1),
                                     ivec2(-1, 0), ivec2(2, 0), ivec2(-1, 1), ivec2(2, 1), ivec2(0, 2), ivec2(1, 2));
    vec3 seen[12];
    float b[12];
    for (int i = 0; i < 12; ++i) { seen[i] = point(first + PLACES[i]); b[i] = brightness(seen[i]); }

    Grain g = Grain(vec2(0.0), 0.0);
    vec2 rest = 1.0 - part;
    feel(g, rest.x * rest.y, b[4], b[6], b[0], b[1], b[2]);
    feel(g, part.x * rest.y, b[5], b[0], b[1], b[7], b[3]);
    feel(g, rest.x * part.y, b[0], b[8], b[2], b[3], b[10]);
    feel(g, part.x * part.y, b[1], b[2], b[3], b[9], b[11]);
    float strength = length(g.along);
    vec2 along = strength > 1.0 / 512.0 ? g.along / strength : vec2(1.0, 0.0);
    float clear = 0.25 * g.clear * g.clear;
    float diagonal = 1.0 / max(abs(along.x), abs(along.y));
    vec2 stretch = vec2(1.0 + (diagonal - 1.0) * clear, 1.0 - 0.5 * clear);
    float lobe = mix(0.5, EDGE_LOBE, clear);

    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int i = 0; i < 12; ++i) {
        float w = weight(vec2(PLACES[i]) - part, along, stretch, lobe);
        sum += w * seen[i];
        weights += w;
    }
    vec3 plain = mix(mix(seen[0], seen[1], part.x), mix(seen[2], seen[3], part.x), part.y);
    vec3 fine = sum / weights;
    // never past what is around it: no halos
    vec3 low = min(min(seen[0], seen[1]), min(seen[2], seen[3])), high = max(max(seen[0], seen[1]), max(seen[2], seen[3]));
    outColor = vec4(clamp(fine + (fine - plain) * DETAIL, low, high), 1.0);
}

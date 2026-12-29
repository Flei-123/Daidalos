#version 450
#extension GL_GOOGLE_include_directive : require
// How much of the surroundings a surface can see, from the depth buffer alone,
// at half resolution: 1 = open, 0 = buried.
//
//   SSAO  sample points in the hemisphere over the surface, tested against the
//         depth buffer. Cheap.
//   GTAO  for a few screen directions, find how high the horizon stands on both
//         sides and integrate the visible arc (Jimenez et al. 2016). Costs
//         more, and gives corners a gradient instead of a grey band.
//
// The radius is a length in the world, so a contact shadow keeps its size when
// the camera walks towards it.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;       // rectangle of the camera, full size pixels
    vec4 settings;   // x = radius in metres, y = 1 for GTAO
} P;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265;

ivec2 inside_view(vec2 pixel) {
    return ivec2(clamp(pixel, P.view.xy, P.view.xy + P.view.zw - 1.0));
}

vec3 position_at(ivec2 pixel) {
    return world_at(vec2(pixel) + 0.5, texelFetch(uDepth, pixel, 0).r, P.view);
}

// Of each pair of neighbours the nearer one, so the normal does not bend at the
// edge of an object.
vec3 normal_at(ivec2 pixel, vec3 at) {
    vec3 left = at - position_at(inside_view(vec2(pixel) - vec2(1, 0)));
    vec3 right = position_at(inside_view(vec2(pixel) + vec2(1, 0))) - at;
    vec3 above = at - position_at(inside_view(vec2(pixel) - vec2(0, 1)));
    vec3 below = position_at(inside_view(vec2(pixel) + vec2(0, 1))) - at;
    // at the border of the view a neighbour is the pixel itself
    bool take_left = dot(right, right) < 1e-12 || (dot(left, left) > 1e-12 && dot(left, left) < dot(right, right));
    bool take_above = dot(below, below) < 1e-12 || (dot(above, above) > 1e-12 && dot(above, above) < dot(below, below));
    return normalize(cross(take_above ? above : below, take_left ? left : right));
}

float hemisphere_occlusion(vec3 at, vec3 N, float radius, float noise) {
    int samples = samples_here(12, 4);
    float shift = fract(0.5 + F.quality.w * 0.7548776662);
    vec3 T = normalize(cross(N, abs(N.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 B = cross(N, T);
    float occluded = 0.0;
    for (int i = 0; i < samples; ++i) {
        float part = (float(i) + shift) / float(samples);
        float angle = (noise + float(i) * 0.61803399) * 2.0 * PI;
        // cosine distributed direction, samples denser near the surface
        float sine = sqrt(part);
        vec3 dir = (T * cos(angle) + B * sin(angle)) * sine + N * sqrt(1.0 - part);
        vec3 probe = at + dir * radius * mix(0.15, 1.0, fract(part * 7.0 + noise));
        vec4 clip = F.viewproj * vec4(probe, 1.0);
        if (clip.w <= 0.0) continue;
        ivec2 pixel = inside_view(pixel_of_ndc(clip.xy / clip.w, P.view));
        float stored = texelFetch(uDepth, pixel, 0).r;
        if (stored >= clip.z / clip.w) continue;
        vec3 blocker = position_at(pixel) - at;
        // only what rises over the surface and is close enough to matter
        if (dot(blocker, N) < 0.02 * radius) continue;
        occluded += smoothstep(2.0, 1.0, length(blocker) / radius);
    }
    return occluded / float(samples);
}

// Cosine of the highest horizon along one screen direction.
float horizon(vec2 origin, vec3 at, vec3 V, vec2 step_pixels, float lowest, float radius, float noise) {
    const int STEPS = 4;
    float highest = lowest;
    for (int i = 0; i < STEPS; ++i) {
        float part = (float(i) + noise) / float(STEPS);
        // at least one pixel per step: a sample of the surface itself says nothing
        vec2 offset = step_pixels * part * part + normalize(step_pixels) * float(i + 1);
        ivec2 pixel = inside_view(origin + offset);
        vec3 delta = position_at(pixel) - at;
        float len = length(delta);
        if (len < 1e-4) continue;
        float fade = clamp(1.0 - (len * len) / (radius * radius), 0.0, 1.0);
        highest = max(highest, mix(lowest, dot(delta / len, V), fade));
    }
    return highest;
}

float horizon_visibility(vec2 origin, vec3 at, vec3 N, float radius, float noise) {
    int slices = samples_here(4, 2);        // two across each other: one alone favours some directions
    vec3 V = view_direction(origin, P.view);
    vec4 edge = F.viewproj * vec4(at + F.cam_right.xyz * radius, 1.0);
    float reach = length(pixel_of_ndc(edge.xy / edge.w, P.view) - origin);
    reach = min(reach, P.view.w * 0.25);
    float visible = 0.0, open = 0.0;
    for (int i = 0; i < slices; ++i) {
        float phi = (float(i) + noise) * PI / float(slices);
        vec2 dir = vec2(cos(phi), sin(phi));
        // screen y points down, the camera's up vector does not
        vec3 along = F.cam_right.xyz * dir.x - F.cam_up.xyz * dir.y;
        vec3 flat_along = along - dot(along, V) * V;
        vec3 axis = normalize(cross(along, V));
        vec3 in_slice = N - axis * dot(N, axis);
        float len = max(length(in_slice), 1e-4);
        float tilt = sign(dot(flat_along, in_slice)) * acos(clamp(dot(in_slice, V) / len, -1.0, 1.0));
        float ahead = horizon(origin, at, V, dir * reach, cos(tilt + PI * 0.5), radius, fract(noise * 7.0 + float(i) * 0.618));
        float behind = horizon(origin, at, V, -dir * reach, cos(tilt - PI * 0.5), radius, fract(noise * 7.0 + float(i) * 0.618));
        float h0 = -acos(clamp(behind, -1.0, 1.0)), h1 = acos(clamp(ahead, -1.0, 1.0));
        float arc0 = (cos(tilt) + 2.0 * h0 * sin(tilt) - cos(2.0 * h0 - tilt)) * 0.25;
        float arc1 = (cos(tilt) + 2.0 * h1 * sin(tilt) - cos(2.0 * h1 - tilt)) * 0.25;
        visible += len * (arc0 + arc1);
        open += len * (cos(tilt) + tilt * sin(tilt));
    }
    // Against the same few slices with nothing in the way: their sum is only on
    // average 1, and the rest would show as shade on bare walls.
    return visible / max(open, 1e-4);
}

void main() {
    ivec2 pixel = inside_view(floor(gl_FragCoord.xy) * 2.0);
    float depth = texelFetch(uDepth, pixel, 0).r;
    if (depth >= SKY_DEPTH) { outColor = vec4(1.0); return; }
    vec3 at = position_at(pixel);
    vec3 N = normal_at(pixel, at);
    vec2 origin = vec2(pixel) + 0.5;
    if (dot(N, view_direction(origin, P.view)) < 0.0) N = -N;
    // a 4x4 pattern, exactly what noise_blur.frag averages away, and another one in the next picture
    float noise = fract(interleaved_noise(mod(floor(gl_FragCoord.xy), 4.0)) + F.quality.w * 0.61803399);
    // lifted off the surface, or depth precision shades distant flat walls
    vec3 lifted = at + N * length(F.cam_pos.xyz - at) * 0.001;
    float visible = P.settings.y > 0.5 ? horizon_visibility(origin, lifted, N, P.settings.x, noise)
                                       : 1.0 - hemisphere_occlusion(lifted, N, P.settings.x, noise);
    outColor = vec4(clamp(visible, 0.0, 1.0));
}

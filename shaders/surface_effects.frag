#version 450
#extension GL_GOOGLE_include_directive : require
// Lays contact occlusion, floor reflections and light shafts over the lit scene,
// in linear light. Each part is skipped when its setting is 0.
//
// The scene is shaded in one forward pass, so occlusion cannot be taken from
// the indirect light alone; it darkens the whole surface and is faded out where
// fog has already replaced it.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/reflection_probes.glsl"
#include "include/fog.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 1, binding = 2) uniform sampler2D uOcclusion;   // half size
layout(set = 1, binding = 3) uniform sampler2D uSurface;     // normal, 1 - reflectance
layout(set = 1, binding = 4) uniform sampler2D uShafts;      // half size

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = occlusion strength, y = reflection strength, z = picture of a resting camera,
                     // w = 1 with light shafts
} P;

layout(location = 0) out vec4 outColor;

const float LEVEL_FLOOR = 0.9;     // how upright a normal has to be to reflect
const float SHARP = 0.1;           // roughness of what reflects here, near enough
const float REACH = 30.0;          // metres a reflection ray travels
// Moves the noise so that the pictures antialiasing averages do not repeat it.
const float NOISE_PER_PICTURE = 5.588238;

// The four nearest half size texels, weighted by how well their depth fits:
// rgb = light shafts, a = occlusion.
vec4 half_size_at(vec2 pixel, float here) {
    vec2 at = pixel * 0.5 - 0.5;
    ivec2 base = ivec2(floor(at));
    vec2 f = fract(at);
    ivec2 low = ivec2(P.view.xy) / 2, high = ivec2(P.view.xy + P.view.zw - 1.0) / 2;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 corner = ivec2(i & 1, i >> 1);
        ivec2 texel = clamp(base + corner, low, high);
        ivec2 full = min(texel * 2, textureSize(uDepth, 0) - 1);
        float there = length(world_at(vec2(full) + 0.5, texelFetch(uDepth, full, 0).r, P.view) - F.cam_pos.xyz);
        vec2 near = mix(1.0 - f, f, vec2(corner));
        float weight = (near.x * near.y + 0.01) * (exp(-abs(there - here) / (here * 0.02)) + 1e-4);
        sum += vec4(texelFetch(uShafts, texel, 0).rgb, texelFetch(uOcclusion, texel, 0).r) * weight;
        weights += weight;
    }
    return sum / weights;
}

const float NOTHING = -REACH;      // no scene behind the point: sky, or the floor

// Distance the point lies behind what the camera sees there; negative = in front.
// Whatever does not rise over the reflecting floor is the floor itself, which a
// shallow ray would otherwise hit in the next pixel.
float behind_scene(vec3 point, ivec2 pixel, vec4 floor_plane) {
    float depth = texelFetch(uDepth, pixel, 0).r;
    if (depth >= SKY_DEPTH) return NOTHING;
    vec3 seen = world_at(vec2(pixel) + 0.5, depth, P.view);
    float away = length(seen - F.cam_pos.xyz);
    if (dot(seen, floor_plane.xyz) - floor_plane.w < 0.004 * away) return NOTHING;
    return length(point - F.cam_pos.xyz) - away;
}

// A ray as the camera sees it: even steps along `share` are even steps across
// the picture, so small things are not stepped over however far away they are.
struct ScreenRay {
    vec3 from, dir;
    float reach;             // metres
    vec2 ndc_from, ndc_to;
    float w_from, w_to;
};

ScreenRay screen_ray(vec3 from, vec3 dir) {
    ScreenRay r;
    r.from = from;
    r.dir = dir;
    r.reach = REACH;
    vec4 a = F.viewproj * vec4(from, 1.0);
    float w_per_metre = (F.viewproj * vec4(dir, 0.0)).w;
    const float NEAREST_W = 0.05;
    if (a.w + w_per_metre * REACH < NEAREST_W) r.reach = (NEAREST_W - a.w) / w_per_metre;
    vec4 b = F.viewproj * vec4(from + dir * r.reach, 1.0);
    r.ndc_from = a.xy / a.w;
    r.ndc_to = b.xy / b.w;
    r.w_from = a.w;
    r.w_to = b.w;
    return r;
}

// Share of the ray at which it leaves the picture.
float leaves_picture(ScreenRay r) {
    vec2 way = r.ndc_to - r.ndc_from;
    vec2 side = mix(vec2(-1.0), vec2(1.0), greaterThanEqual(way, vec2(0.0)));
    vec2 room = (side - r.ndc_from) / (side * max(abs(way), vec2(1e-6)));
    return clamp(min(room.x, room.y), 0.0, 1.0);
}

float metres_at(ScreenRay r, float share) {
    return r.reach * share * r.w_from / mix(r.w_to, r.w_from, share);
}

ivec2 pixel_at(ScreenRay r, float share) {
    vec2 pixel = pixel_of_ndc(mix(r.ndc_from, r.ndc_to, share), P.view);
    return ivec2(clamp(pixel, P.view.xy, P.view.xy + P.view.zw - 1.0));
}

float behind_at(ScreenRay r, float share, vec4 floor_plane) {
    return behind_scene(r.from + r.dir * metres_at(r, share), pixel_at(r, share), floor_plane);
}

float border_fade(ivec2 pixel) {
    vec2 border = 1.0 - abs(ndc_of_pixel(vec2(pixel) + 0.5, P.view));
    return smoothstep(0.0, 0.12, min(border.x, border.y));
}

// rgb = what the ray hits, a = how far to trust it.
vec4 reflected(vec3 at, vec3 N, vec3 dir, float noise) {
    const int STEPS = 40;
    vec4 floor_plane = vec4(N, dot(N, at));
    ScreenRay ray = screen_ray(at, dir);
    float last = leaves_picture(ray);
    float previous = 0.0;
    bool in_front = true;
    vec4 beside = vec4(0.0);
    for (int i = 0; i < STEPS; ++i) {
        float part = (float(i) + 0.3 + 0.7 * noise) / float(STEPS);
        float share = last * mix(part, part * part, 0.5);     // finer where things touch the floor
        float behind = behind_at(ray, share, floor_plane);
        if (behind > 0.0 && in_front) {
            float low = previous, high = share;
            for (int k = 0; k < 8; ++k) {
                float middle = (low + high) * 0.5;
                if (behind_at(ray, middle, floor_plane) > 0.0) high = middle; else low = middle;
            }
            float metres = metres_at(ray, high);
            float far_fade = smoothstep(REACH, REACH * 0.6, metres);
            float tolerance = 0.03 + 0.01 * length(at + dir * metres - F.cam_pos.xyz);
            float touched = 1.0 - smoothstep(tolerance, 3.0 * tolerance, behind_at(ray, high, floor_plane));
            ivec2 pixel = pixel_at(ray, high);
            if (touched > 0.0) {
                vec4 hit = vec4(texelFetch(uScene, pixel, 0).rgb, border_fade(pixel) * far_fade);
                return mix(beside, hit, touched);
            }
            // The depth jumps here: the ray passed behind that object, and what
            // it goes on to hit is hidden. The surface next to it stands in.
            if (beside.a == 0.0) {
                pixel = pixel_at(ray, low);
                float near = 1.0 - smoothstep(0.3, 1.5, -behind_at(ray, low, floor_plane));
                beside = vec4(texelFetch(uScene, pixel, 0).rgb, near * border_fade(pixel) * far_fade);
            }
        }
        previous = share;
        in_front = behind <= 0.0;
    }
    return beside;
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = texelFetch(uScene, pixel, 0).rgb;
    float depth = texelFetch(uDepth, pixel, 0).r;
    vec3 at = world_at(gl_FragCoord.xy, depth, P.view);
    float away = length(at - F.cam_pos.xyz);
    bool sky = depth >= SKY_DEPTH;
    float arrives = sky ? 0.0 : clear_air((at - F.cam_pos.xyz) / away, away);
    vec4 half_size = P.settings.x > 0.0 || P.settings.w > 0.0 ? half_size_at(gl_FragCoord.xy, away) : vec4(0.0);

    if (P.settings.x > 0.0 && !sky) color *= mix(1.0, pow(half_size.a, P.settings.x), arrives);
    if (P.settings.y > 0.0 && !sky) {
        vec4 surface = texelFetch(uSurface, pixel, 0);
        float reflectance = (1.0 - surface.a) * P.settings.y * arrives;
        vec3 N = normalize(surface.xyz * 2.0 - 1.0);
        if (reflectance > 0.004 && N.y > LEVEL_FLOOR) {
            vec3 dir = reflect(-view_direction(gl_FragCoord.xy, P.view), N);
            vec4 hit = reflected(at, N, dir, interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * P.settings.z));
            // the surface already shows its probe: that part makes way for the hit
            vec4 shown = probe_reflection(at, dir, SHARP);
            color += (hit.rgb - mix(color, shown.rgb, shown.a)) * clamp(reflectance, 0.0, 1.0) * hit.a;
            color = max(color, vec3(0.0));
        }
    }
    if (P.settings.w > 0.0) color += half_size.rgb;
    outColor = vec4(color, 1.0);
}

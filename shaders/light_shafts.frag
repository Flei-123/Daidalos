#version 450
#extension GL_GOOGLE_include_directive : require
// Light of the sun and the lamps that the air throws towards the camera, at half
// size. What the air takes away, and the ambient light in it, is apply_fog().

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/lighting.glsl"

layout(set = 1, binding = 0) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = strength, y = picture of a resting camera
} P;

layout(location = 0) out vec4 outColor;

const int SUN_STEPS = 20, LAMP_STEPS = 6;
const float SUN_REACH = 60.0;               // metres; the widest shadow map ends about there
const float NOISE_PER_PICTURE = 5.588238;   // as in surface_effects.frag
const float FORWARD = 0.55;                 // droplets mostly throw light onwards

// Share of the light coming along `from` that leaves along `to`; 1 on average.
float scattered(vec3 from, vec3 to) {
    float g = FORWARD, c = dot(from, to);
    return (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * c, 1.5);
}

float droplets(vec3 at) {
    return F.ground_color.w + F.ground_fog.x * exp(-max(at.y, 0.0) * F.ground_fog.y);
}

float sun_reaches(vec3 at) {
    if (F.cam_pos.w < 0.5) return 1.0;
    float away = length(at - F.cam_pos.xyz);
    int map = away > F.cascade_split.y ? 2 : away > F.cascade_split.x ? 1 : 0;
    vec4 seen = F.lightviewproj[map] * vec4(at, 1.0);
    vec3 p = vec3(seen.xy * 0.5 + 0.5, seen.z);
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    return texture(uShadow, vec4(p.xy, float(map), p.z - 0.0005));
}

vec3 sun_shafts(vec3 dir, float metres, float noise) {
    if (F.sun_dir.w <= 0.0) return vec3(0.0);
    float reach = min(metres, SUN_REACH), stride = reach / float(SUN_STEPS), sum = 0.0;
    for (int i = 0; i < SUN_STEPS; ++i) {
        float t = (float(i) + noise) * stride;
        vec3 at = F.cam_pos.xyz + dir * t;
        sum += droplets(at) * clear_air(dir, t) * sun_reaches(at);
    }
    return F.sun_color.rgb * F.sun_dir.w * sum * stride * scattered(-normalize(F.sun_dir.xyz), -dir);
}

float lamp_reaches(Light lg, vec3 at, vec3 to_light, float dist) {
    float edge = clamp(1.0 - pow(dist / lg.range, 4.0), 0.0, 1.0);
    float share = edge * edge;
    if (lg.type > 0.5) {
        float t = clamp((dot(-to_light, normalize(lg.direction)) - lg.cos_outer) / max(lg.cos_inner - lg.cos_outer, 1e-4), 0.0, 1.0);
        share *= t * t;
    }
    if (share > 0.0 && lg.shadow_map > 0.5)
        share *= spot_shadow_factor(at, to_light, 1.0, to_light, dist, int(lg.shadow_map) - 1);
    return share;
}

// The samples are spread by the angle seen from the lamp, so most of them fall
// where it is near and bright (C. Kulla, "Equiangular Sampling").
vec3 lamp_shaft(Light lg, vec3 dir, float metres, float noise) {
    vec3 to_lamp = lg.position - F.cam_pos.xyz;
    float along = dot(to_lamp, dir);
    float beside2 = max(dot(to_lamp, to_lamp) - along * along, 1e-4);
    if (beside2 >= lg.range * lg.range) return vec3(0.0);
    float half_way = sqrt(lg.range * lg.range - beside2);
    float first = max(along - half_way, 0.0), last = min(along + half_way, metres);
    if (last <= first) return vec3(0.0);
    float beside = sqrt(beside2);
    float a0 = atan((first - along) / beside), a1 = atan((last - along) / beside);
    float sum = 0.0;
    for (int i = 0; i < LAMP_STEPS; ++i) {
        float t = along + beside * tan(mix(a0, a1, (float(i) + noise) / float(LAMP_STEPS)));
        vec3 at = F.cam_pos.xyz + dir * t, to_light = lg.position - at;
        float dist = max(length(to_light), 1e-3);
        to_light /= dist;
        sum += droplets(at) * clear_air(dir, t) * lamp_reaches(lg, at, to_light, dist) * scattered(-to_light, -dir);
    }
    return lg.color * lg.intensity * sum * (a1 - a0) / (beside * float(LAMP_STEPS));
}

void main() {
    vec2 pixel = min(floor(gl_FragCoord.xy) * 2.0, vec2(textureSize(uDepth, 0) - 1)) + 0.5;
    float depth = texelFetch(uDepth, ivec2(pixel), 0).r;
    vec3 dir = -view_direction(pixel, P.view);
    float metres = length(world_at(pixel, depth, P.view) - F.cam_pos.xyz);
    float noise = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * P.settings.y);
    vec3 light = sun_shafts(dir, metres, noise);
    int lamps = int(F.cascade_split.w + 0.5);
    for (int i = 0; i < lamps; ++i) light += lamp_shaft(gLights.items[i], dir, metres, noise);
    // all directions together share what a droplet throws; light is kept over pi
    outColor = vec4(light * 0.25 * P.settings.x, 1.0);
}

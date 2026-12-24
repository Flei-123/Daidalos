#version 450
#extension GL_GOOGLE_include_directive : require
// One falling drop per six vertices, smeared to a streak by the exposure. The
// drops fill a box that goes along with the camera but stand still in the world:
// leaving on one side, a drop comes back in on the other.

#include "include/frame.glsl"
#include "include/rain_cover.glsl"

struct Lamp { vec4 place_range; vec4 color_intensity; vec4 direction_inner; vec4 outer_type; };
layout(std430, set = 0, binding = 3) readonly buffer Lights { Lamp items[]; } gLights;

layout(location = 0) out vec3 vColor;
layout(location = 1) out vec2 vAcross;      // x = -1..1 over the streak, y = 0..1 along it

const vec3 BOX = vec3(16.0, 12.0, 16.0);    // metres
const vec3 FALL = vec3(0.6, -8.5, 0.25);    // metres per second
const float EXPOSED = 0.045;                // seconds a drop is seen moving
const float HALF_WIDTH = 0.0014;
const vec2 IN_FOCUS = vec2(0.8, 3.0);       // metres: nearer drops blur away in a real lens

vec3 scattered_place(uint drop) {
    uvec3 h = uvec3(drop * 1597334673u, drop * 3812015801u, drop * 2798796415u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return vec3(h) / 4294967295.0;
}

vec3 light_at(vec3 at) {
    vec3 light = mix(F.ground_color.rgb, F.sky_color.rgb, 0.6) * F.sky_color.w;
    int lamps = int(F.cascade_split.w + 0.5);
    for (int i = 0; i < lamps; ++i) {
        Lamp lamp = gLights.items[i];
        vec3 to_lamp = lamp.place_range.xyz - at;
        float dist = length(to_lamp), reach = lamp.place_range.w;
        if (dist >= reach) continue;
        float edge = 1.0 - pow(dist / reach, 4.0), share = edge * edge / max(dist * dist, 0.1);
        if (lamp.outer_type.y > 0.5) {
            float facing = dot(-to_lamp / dist, normalize(lamp.direction_inner.xyz));
            share *= smoothstep(lamp.outer_type.x, lamp.direction_inner.w, facing);
        }
        light += lamp.color_intensity.rgb * lamp.color_intensity.w * share;
    }
    return light;
}

void main() {
    const vec2 CORNER[6] = vec2[6](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexIndex % 6];
    vec3 share = scattered_place(uint(gl_VertexIndex / 6));
    vec3 moved = share * BOX + FALL * (0.85 + 0.3 * share.z) * F.weather.z;
    vec3 at = F.cam_pos.xyz + mod(moved - F.cam_pos.xyz, BOX) - 0.5 * BOX;

    vec3 along = normalize(FALL);
    vec3 across = normalize(cross(along, at - F.cam_pos.xyz));
    float away = length(at - F.cam_pos.xyz);
    // thinner than a pixel it would flicker: keep the width, take the light down
    float half_pixel = away * 0.0011, half_width = max(HALF_WIDTH, half_pixel);
    vec3 world = at + across * corner.x * half_width + FALL * EXPOSED * corner.y;
    gl_Position = F.viewproj * vec4(world, 1.0);
    if (away < IN_FOCUS.x || open_to_sky(at) < 0.5) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
    float seen = smoothstep(IN_FOCUS.x, IN_FOCUS.y, away) * (1.0 - smoothstep(0.35, 0.5, away / BOX.x));
    vColor = light_at(at) * (HALF_WIDTH / half_width) * seen;
    vAcross = corner;
}

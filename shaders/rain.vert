#version 450
#extension GL_GOOGLE_include_directive : require
// One falling drop per six vertices, smeared to a streak by the exposure. The
// drops fill a box that goes along with the camera but stand still in the world:
// leaving on one side, a drop comes back in on the other.

#include "include/frame.glsl"
#include "include/rain_cover.glsl"
#include "include/lamps.glsl"
#include "include/motion.glsl"

layout(location = 0) out vec3 vColor;
layout(location = 1) out vec2 vAcross;      // x = -1..1 over the streak, y = 0..1 along it

const vec3 BOX = vec3(16.0, 12.0, 16.0);    // metres
const float FALL = 8.5;                     // metres per second
const float EXPOSED = 0.022;                // seconds a drop is seen moving
const float LONGEST = 0.3;                  // metres of a streak, or a hurricane draws lines across the picture
const float HALF_WIDTH = 0.0007;
const float SMALLEST = 0.8;                 // share of the light of the largest drop that the smallest shows
const float BRIGHTEST = 1.5;                // light after exposure that no drop passes: a lamp in the hand shines on those
                                            // before the eyes from so near that they would hide everything behind them
const float FROM_ABOVE = 16.0;              // times the light of sun or moon: tuned so that thin drops still show
                                            // at night far from any lamp
const vec2 IN_FOCUS = vec2(1.0, 4.0);       // metres: nearer drops blur away in a real lens

vec3 scattered_place(uint drop) {
    uvec3 h = uvec3(drop * 1597334673u, drop * 3812015801u, drop * 2798796415u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return vec3(h) / 4294967295.0;
}

vec3 light_at(vec3 at) {
    // a drop bends the whole sky towards the eye, so moon and lightning show in it too
    vec3 light = mix(F.ground_color.rgb, F.sky_color.rgb, 0.6) * F.sky_color.w + F.sun_color.rgb * F.sun_dir.w * FROM_ABOVE;
    int cell = lamp_cell(at);
    for (int i = next_lamp(cell, 0); i >= 0; i = next_lamp(cell, i + 1)) {
        Light lamp = gLights.items[i];
        vec3 to_lamp = lamp.position - at;
        float dist = length(to_lamp);
        if (dist >= lamp.range) continue;
        light += lamp.color * lamp.intensity * lamp_falloff_in_air(lamp, to_lamp / dist, dist) / max(dist * dist, 0.1);
    }
    return light;
}

vec3 without_glare(vec3 light) {
    float shown = max(light.r, max(light.g, light.b)) * F.weather.w;
    return light * (BRIGHTEST / (BRIGHTEST + shown));
}

void main() {
    const vec2 CORNER[6] = vec2[6](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexIndex % 6];
    vec3 share = scattered_place(uint(gl_VertexIndex / 6));
    vec3 moved = share * BOX;
    float fall = FALL * (0.85 + 0.3 * share.z);
    moved.y -= fall * F.weather.z;
    moved.xz += F.rain_wind.zw;
    vec3 at = F.cam_pos.xyz + mod(moved - F.cam_pos.xyz, BOX) - 0.5 * BOX;

    // while the shutter is open it goes its way in the picture, which is also that of the camera
    vec3 falls = vec3(F.rain_wind.x, -fall, F.rain_wind.y) + passed_by(at, F.seen_earlier) * F.shutter.z;
    vec3 along = normalize(falls);
    vec3 across = normalize(cross(along, at - F.cam_pos.xyz));
    float away = length(at - F.cam_pos.xyz);
    // thinner than a pixel it would flicker: keep the width, take the light down
    float half_pixel = away * F.rays.z * 0.5, half_width = max(HALF_WIDTH, half_pixel);
    vec3 world = at + across * corner.x * half_width + along * min(length(falls) * EXPOSED, LONGEST) * corner.y;
    gl_Position = F.viewproj * vec4(world, 1.0);
    if (away < IN_FOCUS.x || open_to_sky(at) < 0.5) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
    float seen = smoothstep(IN_FOCUS.x, IN_FOCUS.y, away) * (1.0 - smoothstep(0.35, 0.5, away / BOX.x));
    float size = mix(SMALLEST, 1.0, share.x * share.x);
    float light_share = (HALF_WIDTH / half_width) * size * seen * (FALL / length(falls));   // faster, so shorter at each place
    vColor = without_glare(light_at(at)) * light_share;
    vAcross = corner;
}

// The light of the scene on a small cloud, once per corner: what each of its six sides
// gets. How it goes on inside is in the pictures of the puffs. Needs
// include/frame.glsl and include/fog.glsl first.

#include "hemisphere.glsl"
#include "lamps.glsl"
#include "shadow_maps.glsl"
#include "baked_light.glsl"

const float AROUND = 0.33;          // of each side in the light from everywhere: their maps let half of it through

struct Sides { vec3 light[6]; };    // from the right, above, the eye, the left, below, behind

// Droplets and soot throw light mostly onwards: bright in front of a lamp, dull beside
// it. 1 on average.
float thrown(vec3 from, vec3 to, float onwards) {
    float spread = 1.0 + onwards * onwards - 2.0 * onwards * dot(from, to);
    return (1.0 - onwards * onwards) / (spread * sqrt(spread));
}

vec3 light_around(vec3 at, vec3 dir) {
    vec3 open = hemisphere_light(dir);
    if (!BAKED_LIGHT) return open;
    float inside;
    vec3 near = probe_light(at, dir, inside);
    return mix(open, near, inside);
}

float sun_at(vec3 at) {
    float smoke = SMOKE_SHADOW ? smoke_shadow(at) : 1.0;
    if (F.cam_pos.w < 0.5) return smoke;
    float away = length(at - F.cam_pos.xyz);
    int map = away > F.cascade_split.y ? 2 : away > F.cascade_split.x ? 1 : 0;
    vec4 seen = F.lightviewproj[map] * vec4(at, 1.0);
    vec3 p = vec3(seen.xy * 0.5 + 0.5, seen.z);
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return smoke;
    return smoke * texture(uShadow, vec4(p.xy, float(map), p.z - 0.0005));
}

// A cloud `size` wide is never as near to a lamp as its middle: its light is spread over
// all of it, or a puff that drifts through a flame would flash up.
float lamp_at(Light lg, vec3 at, vec3 to_light, float dist, float size) {
    float share = lamp_falloff_in_air(lg, to_light, dist) / (dist * dist + lamp_width2(lg) + 0.25 * size * size);
    if (!SPOT_SHADOWS || share <= 0.0 || lg.shadow_map < 0.5) return share;
    int map = lamp_map(lg, to_light);
    vec3 p;
    return on_lamp_map(at, map, p) ? share * texture(uLampShadow, vec4(p.xy, float(map), p.z)) : share;
}

void shine(inout Sides s, mat3 axes, vec3 toward, vec3 light) {
    vec3 along = toward * axes;                         // the squares add up to 1
    vec3 front = max(along, 0.0), back = max(-along, 0.0);
    for (int i = 0; i < 3; ++i) {
        s.light[i] += light * front[i] * front[i];
        s.light[i + 3] += light * back[i] * back[i];
    }
}

// `axes`: right, up and towards the eye of the picture. `onwards` as in thrown().
Sides light_on(vec3 at, float size, mat3 axes, vec3 to_eye, float onwards) {
    Sides s;
    for (int i = 0; i < 3; ++i) {
        s.light[i] = light_around(at, axes[i]) * AROUND;
        s.light[i + 3] = light_around(at, -axes[i]) * AROUND;
    }
    if (F.sun_dir.w > 0.0) {
        vec3 to_sun = normalize(F.sun_dir.xyz);
        shine(s, axes, to_sun, F.sun_color.rgb * F.sun_dir.w * sun_at(at) * thrown(-to_sun, to_eye, onwards));
    }
    int cell = lamp_cell(at);
    for (int i = next_lamp(cell, 0); i >= 0; i = next_lamp(cell, i + 1)) {
        Light lg = gLights.items[i];
        vec3 way = lg.position - at;
        float dist = max(length(way), 1e-3);
        if (dist >= lg.range) continue;
        way /= dist;
        float share = lamp_at(lg, at, way, dist, size);
        if (share > 0.0) shine(s, axes, way, lg.color * lg.intensity * share * thrown(-way, to_eye, onwards));
    }
    return s;
}

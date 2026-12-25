// Light that droplets in the air throw towards someone who looks along a ray: the
// camera (light_shafts.frag), or the water that mirrors it (water.frag). Needs
// include/lighting.glsl first. What the air takes away is in fog.glsl.

const int SUN_STEPS = 20, LAMP_STEPS = 6;
const float SUN_REACH = 60.0;               // metres; the widest shadow map ends about there
const float FORWARD = 0.55;                 // droplets mostly throw light onwards

// Share of the light coming along `from` that leaves along `to`; 1 on average.
float scattered(vec3 from, vec3 to) {
    float g = FORWARD, c = dot(from, to);
    float spread = 1.0 + g * g - 2.0 * g * c;
    return (1.0 - g * g) / (spread * sqrt(spread));
}

float droplets(vec3 at) { return F.ground_color.w + ground_fog_at(at); }

// As clear_air(), but without looking for banks on the way: that would be a walk for
// every step of this one.
float clear_way(vec3 from, vec3 dir, float metres) {
    float even = metres * F.ground_color.w;
    return exp(-even * even - F.ground_fog.x * layer_depth(from.y - ground_fog_level(), dir.y, metres, F.ground_fog.y));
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

vec3 sun_shafts(vec3 from, vec3 dir, float metres, float noise) {
    if (F.sun_dir.w <= 0.0) return vec3(0.0);
    float reach = min(metres, SUN_REACH), stride = reach / float(SUN_STEPS), sum = 0.0;
    for (int i = 0; i < SUN_STEPS; ++i) {
        float t = (float(i) + noise) * stride;
        vec3 at = from + dir * t;
        sum += droplets(at) * clear_way(from, dir, t) * sun_reaches(at);
    }
    return F.sun_color.rgb * F.sun_dir.w * sum * stride * scattered(-normalize(F.sun_dir.xyz), -dir);
}

float lamp_reaches(Light lg, vec3 at, vec3 to_light, float dist) {
    float share = lamp_falloff_in_air(lg, to_light, dist);
    if (share <= 0.0 || lg.shadow_map < 0.5) return share;
    // the air has no surface that could shadow itself, and the blur that follows
    // is wider than any filter here
    int map = int(lg.shadow_map) - 1;
    vec3 p;
    return on_spot_map(at, map, p) ? share * texture(uSpotShadow, vec4(p.xy, float(map), p.z)) : share;
}

// Square of the distance within which a lamp stops getting brighter as one comes
// nearer: a point does not, a glowing surface does once it fills the view.
float lamp_softness(Light lg) {
    if (lg.type < AREA_LAMP) return 0.0;
    vec2 half_size = unpackHalf2x16(floatBitsToUint(lg.cos_outer));
    return 4.0 * half_size.x * half_size.y / 3.14159265;
}

// The samples are spread by the angle seen from the lamp, so most of them fall
// where it is near and bright (C. Kulla, "Equiangular Sampling").
vec3 lamp_shaft(Light lg, vec3 from, vec3 dir, float metres, float noise) {
    vec3 to_lamp = lg.position - from;
    float along = dot(to_lamp, dir);
    float beside2 = max(dot(to_lamp, to_lamp) - along * along, 1e-4);
    if (beside2 >= lg.range * lg.range) return vec3(0.0);
    float half_way = sqrt(lg.range * lg.range - beside2);
    float first = max(along - half_way, 0.0), last = min(along + half_way, metres);
    if (last <= first) return vec3(0.0);
    float beside = sqrt(beside2 + lamp_softness(lg));
    float a0 = atan((first - along) / beside), a1 = atan((last - along) / beside);
    float sum = 0.0;
    for (int i = 0; i < LAMP_STEPS; ++i) {
        float t = along + beside * tan(mix(a0, a1, (float(i) + noise) / float(LAMP_STEPS)));
        vec3 at = from + dir * t, to_light = lg.position - at;
        float dist = max(length(to_light), 1e-3);
        to_light /= dist;
        sum += droplets(at) * clear_way(from, dir, t) * lamp_reaches(lg, at, to_light, dist) * scattered(-to_light, -dir);
    }
    return lg.color * lg.intensity * sum * (a1 - a0) / (beside * float(LAMP_STEPS));
}

// All directions together share what a droplet throws; light is kept over pi.
const float SHARE_OF_ALL_DIRECTIONS = 0.25;

vec3 lamps_in_air(vec3 from, vec3 dir, float metres, float noise) {
    vec3 light = vec3(0.0);
    int lamps = int(F.cascade_split.w + 0.5);
    for (int i = 0; i < lamps; ++i) light += lamp_shaft(gLights.items[i], from, dir, metres, noise);
    return light * SHARE_OF_ALL_DIRECTIONS;
}

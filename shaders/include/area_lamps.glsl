// Lamps with a surface: how much of a rectangle's light a point gets, as if
// nothing stood in between. The highlight is the lamp's reflection, blurred by
// the roughness - on a mirror it is the lamp itself. Heitz, Dupuy, Hill and
// Neubelt, "Real-Time Polygonal-Light Shading with Linearly Transformed Cosines".
// Needs include/frame.glsl and include/lamps.glsl first.

layout(constant_id = 10) const bool AREA_LAMPS = false;     // set per pipeline, see ScenePassBits
layout(set = 0, binding = 13) uniform sampler2DArray uLampTable;    // thirdparty/ltc

// Every pixel reads every lamp, also in games without area lamps. So their
// rectangle takes no room of its own: cone_scale is the angle of its width around
// the direction, cos_outer holds half its width and height as half floats
// (src/rhi_vulkan_area_lamps.cpp).
struct AreaLamp {
    vec3 position, direction, right, up;
    float half_width, half_height;
};

AreaLamp area_lamp(Light lg) {
    vec3 d = lg.direction;
    vec3 level = normalize(cross(abs(d.y) > 0.98 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0), d));
    vec3 right = level * cos(lg.cone_scale) + cross(d, level) * sin(lg.cone_scale);
    vec2 size = unpackHalf2x16(floatBitsToUint(lg.cos_outer));
    return AreaLamp(lg.position, d, right, cross(right, d), size.x, size.y);
}

struct AreaShare {
    float diffuse;              // irradiance / pi over the lamp's radiance
    float straight, grazing;    // the highlight: times f0, and what Fresnel adds at the edge
};

// Radiance of the lamp's surface: far away and straight on it has to give what a
// point lamp of the same intensity gives.
vec3 lamp_radiance(Light lg, AreaLamp lamp) {
    return lg.color * (lg.intensity * 3.14159265 / (4.0 * lamp.half_width * lamp.half_height));
}

// The lamp dims towards its range like any other, by the distance of its middle.
float lamp_window(Light lg, float dist2) {
    float share = dist2 / (lg.range * lg.range);
    float window = max(1.0 - share * share, 0.0);
    return window * window;
}

vec3 lamp_point(AreaLamp lg, vec2 at) {    // at = -1..1 across the rectangle
    return lg.position + lg.right * (lg.half_width * at.x) + lg.up * (lg.half_height * at.y);
}

float edge_integral(vec3 a, vec3 b) {
    float x = dot(a, b), y = abs(x);
    float v = (0.8543985 + (0.4965155 + 0.0145206 * y) * y) / (3.4175940 + (4.1616724 + y) * y);
    float angle = x > 0.0 ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v;
    return (a.x * b.y - a.y * b.x) * angle;
}

// Cosine weighted share of the sky, z up, that the rectangle covers.
float covered_share(vec3 corner[4]) {
    vec3 above[5];
    int count = 0;
    for (int i = 0; i < 4; ++i) {
        vec3 a = corner[i], b = corner[(i + 1) & 3];
        if (a.z > 0.0) above[count++] = normalize(a);
        if ((a.z > 0.0) != (b.z > 0.0)) above[count++] = normalize(mix(a, b, a.z / (a.z - b.z)));
    }
    float sum = 0.0;
    for (int i = 0; i < count; ++i) sum += edge_integral(above[i], above[i + 1 < count ? i + 1 : 0]);
    return max(sum, 0.0);
}

// Texel of the table; its axes are the roughness and sqrt(1 - cosine).
vec2 table_place(float roughness, float ndv) {
    return vec2(roughness, sqrt(1.0 - ndv)) * (63.0 / 64.0) + 0.5 / 64.0;
}

// What of evenly bright surroundings a surface reflects: x if it reflects all, y
// if only what Fresnel adds at the edge.
vec2 gloss_share(float roughness, float ndv) {
    return textureLod(uLampTable, vec3(table_place(roughness, ndv), 1.0), 0.0).xy;
}

AreaShare area_share(AreaLamp lg, bool mirrored, vec3 world, vec3 N, vec3 V, float ndv, float roughness) {
    vec3 across = V - N * dot(V, N);
    // looking straight down any direction will do
    across = dot(across, across) > 1e-8 ? normalize(across)
                                        : normalize(abs(N.x) < 0.9 ? cross(N, vec3(1, 0, 0)) : cross(N, vec3(0, 1, 0)));
    mat3 to_surface = transpose(mat3(across, cross(N, across), N));
    vec3 corner[4];
    corner[0] = to_surface * (lamp_point(lg, vec2(-1.0, -1.0)) - world);
    corner[1] = to_surface * (lamp_point(lg, vec2( 1.0, -1.0)) - world);
    corner[2] = to_surface * (lamp_point(lg, vec2( 1.0,  1.0)) - world);
    corner[3] = to_surface * (lamp_point(lg, vec2(-1.0,  1.0)) - world);
    AreaShare share = AreaShare(covered_share(corner), 0.0, 0.0);
    if (!mirrored) return share;

    vec4 m = textureLod(uLampTable, vec3(table_place(roughness, ndv), 0.0), 0.0);
    vec2 size = gloss_share(roughness, ndv);
    mat3 to_lobe = mat3(vec3(m.x, 0.0, m.y), vec3(0.0, 1.0, 0.0), vec3(m.z, 0.0, m.w));
    for (int i = 0; i < 4; ++i) corner[i] = to_lobe * corner[i];
    float gloss = covered_share(corner);
    share.straight = gloss * (size.x - size.y);
    share.grazing = gloss * size.y;
    return share;
}

// The surface of what lives, close up: pores, sweat, the way of the strands. Needs
// lighting.glsl (Surface) and gradient_noise.glsl first.

const float PORE = 0.0011, CREASE = 0.0045, BEAD = 0.0028;      // metres

float fades_out(float pixel, float size) { return 1.0 - smoothstep(0.25, 0.9, pixel / size); }

// Pores and the fine creases between them, and drops of sweat where it is wet.
void skin_relief(vec3 body, float moisture, inout vec3 normal, inout float roughness, inout float occlusion) {
    float pixel = length(fwidth(body));
    float near = fades_out(pixel, PORE), mid = fades_out(pixel, CREASE);
    if (mid <= 0.0) return;
    vec4 creases = gradient_noise(body / CREASE), pores = gradient_noise(body / PORE);
    normal = normalize(normal - creases.xyz * (0.022 * mid) - pores.xyz * (0.055 * near));
    float pit = smoothstep(0.15, 0.6, -pores.w) * near;
    roughness = clamp(roughness * (1.0 + 0.25 * pit + 0.12 * creases.w * mid), 0.05, 1.0);
    occlusion *= 1.0 - 0.18 * pit;
    if (moisture <= 0.0) return;
    vec4 drops = gradient_noise(body / BEAD + 7.0);
    float bead = smoothstep(0.42 - 0.35 * moisture, 0.5 - 0.3 * moisture, drops.w) * fades_out(pixel, BEAD);
    normal = normalize(normal - drops.xyz * (0.3 * bead));
    roughness = mix(roughness * (1.0 - 0.45 * moisture), 0.09, bead);
}

// Published hair has its strands along v, but that way is one per triangle, and one could
// count them in the gloss. Hair falls: half of that hides the edges.
const float FALLS = 1.2;
vec3 strand_along(vec3 world, vec2 uv, vec3 N) {
    vec3 px = dFdx(world), py = dFdy(world);
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    vec3 way = py * ux.x - px * uy.x;
    float len = length(way);
    way = len > 1e-9 ? way / len : vec3(0.0);
    if (way.y > 0.0) way = -way;
    way += vec3(0.0, -FALLS, 0.0);
    way -= N * dot(way, N);
    len = length(way);
    return len > 1e-3 ? way / len : normalize(cross(N, vec3(1.0, 0.0, 0.0)) + 1e-5);
}

// `nature` = the kind and, behind the comma, the moisture (vk_describe_material).
void make_living(inout Surface s, vec3 body, vec2 uv, float nature) {
    s.living = LIFELESS;
    if (!LIVING) return;
    s.living.kind = int(nature);
    s.living.moisture = fract(nature) * 2.0;
    if (s.living.kind == SKIN) skin_relief(body, s.living.moisture, s.normal, s.roughness, s.occlusion);
    if (s.living.kind == HAIR) s.living.strand = strand_along(s.world, uv, s.normal);
}

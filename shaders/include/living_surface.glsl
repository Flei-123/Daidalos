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

// A face is never one colour: patches of more and less blood, uneven pigment, a few
// freckles. A published skin photo has all of it smoothed away.
const float PATCH = 0.014, SPECKLE = 0.0035, FRECKLE = 0.0022;   // metres
void skin_mottle(vec3 body, inout vec3 albedo, inout float roughness) {
    float pixel = length(fwidth(body)), broad = fades_out(pixel, PATCH);
    if (broad <= 0.0) return;
    float patches = gradient_noise(body / PATCH + 3.0).w * broad;
    albedo *= 1.0 + vec3(0.04, -0.07, -0.06) * patches;
    roughness = clamp(roughness * (1.0 + 0.18 * patches), 0.05, 1.0);
    float seen = fades_out(pixel, SPECKLE);
    if (seen <= 0.0) return;                // the finer two cost a face far off nothing
    albedo *= 1.0 + 0.11 * seen * gradient_noise(body / SPECKLE + 11.0).w;
    float freckle = smoothstep(0.5, 0.75, gradient_noise(body / FRECKLE + 29.0).w) * smoothstep(0.0, 0.5, patches);
    albedo *= mix(vec3(1.0), vec3(0.82, 0.72, 0.66), freckle * fades_out(pixel, FRECKLE));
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

// The pictures of hair are too coarse for single strands: each gets a shade and a side
// of its own, or all of it shines like one piece of plastic.
const float STRANDS = 640.0, WAVES = 5.0;       // across and along a picture
const float STRAY = 0.35;
void part_strands(inout Surface s, vec2 uv) {
    float near = fades_out(length(fwidth(uv)) * STRANDS, 1.0);
    float fine = gradient_noise(vec3(uv * vec2(STRANDS, WAVES), 0.0)).w, lock = gradient_noise(vec3(uv * vec2(STRANDS / 9.0, WAVES * 0.5), 5.0)).w;
    float shade = 0.55 * fine * near + 0.6 * lock;
    s.albedo *= clamp(1.0 + shade, 0.45, 1.7);
    vec3 sideways = cross(s.living.strand, s.normal);
    s.normal = normalize(s.normal + sideways * (0.5 * shade));
    s.living.strand = normalize(s.living.strand + s.normal * (STRAY * shade));      // no two mirror at the same height
}

// Published clothes are smooth as paint: small folds, and threads where one is near.
const float CLOTH_FOLD = 0.045, THREAD = 0.0013;      // metres
void cloth_relief(vec3 body, inout Surface s) {
    float pixel = length(fwidth(body)), near = fades_out(pixel, THREAD);
    vec4 folds = gradient_noise(body * vec3(1.0, 0.45, 1.0) / CLOTH_FOLD) + 0.5 * gradient_noise(body.zxy * vec3(1.0, 1.0, 0.6) / (0.4 * CLOTH_FOLD)).yzxw;
    vec4 threads = gradient_noise(body / THREAD);
    s.normal = normalize(s.normal - folds.xyz * (0.085 * fades_out(pixel, CLOTH_FOLD)) - threads.xyz * (0.07 * near));
    s.occlusion *= clamp(1.0 + 0.3 * folds.w, 0.6, 1.0) * (1.0 + 0.12 * near * threads.w);
}

const float EYE_OPEN = 0.9, EYE_GLINT = 0.1;
const float DARK_SHEEN = 0.5;                   // black hair: a white streak on it reads as plastic

// `nature` = the kind and, behind the comma, the moisture (vk_describe_material).
void make_living(inout Surface s, vec3 body, vec2 uv, float nature) {
    s.living = LIFELESS;
    if (!LIVING) return;
    s.living.kind = int(nature);
    s.living.moisture = fract(nature) * 2.0;
    if (s.living.kind == SKIN) {
        skin_mottle(body, s.albedo, s.roughness);
        skin_relief(body, s.living.moisture, s.normal, s.roughness, s.occlusion);
    }
    if (s.living.kind == EYE) {
        s.occlusion = mix(s.occlusion, 1.0, EYE_OPEN);         // the lids shade an eye far less than a hole of that shape would be
        s.roughness = max(s.roughness, EYE_GLINT);             // a narrower highlight falls between the pixels
    }
    if (s.living.kind == CLOTH) cloth_relief(body, s);
    if (s.living.kind != HAIR) return;
    s.living.strand = strand_along(s.world, uv, s.normal);
    s.living.sheen = mix(DARK_SHEEN, 1.0, sqrt(clamp(dot(s.albedo, vec3(0.3, 0.59, 0.11)), 0.0, 1.0)));
    part_strands(s, uv);
}

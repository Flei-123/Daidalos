// Burnt wood: black blocks with a dull sheen, cracks between them, ash on top, and embers
// that breathe in the cracks. It lies on the body, not in the world, so it moves along.
// Needs include/lighting.glsl (Surface) and include/gradient_noise.glsl first.

layout(constant_id = 19) const bool CHARRED = false;    // set per pipeline, see ScenePassBits

const float BLOCK = 0.042;                  // metres
const float ALIGHT = 0.6;                   // from this much on, burnt wood still glows
const float MEAN_CRACK = 0.17, MEAN_GLOW = 0.11;    // of the surface, for where blocks are too small to see

struct Blocks {
    float gap;      // 0 in the middle of a crack, in blocks
    float tone;     // 0..1, another one per block
};

// The two nearest of the points strewn over a grid; half way between them it cracks.
Blocks blocks_at(vec3 p) {
    vec3 base = floor(p - 0.5);
    float nearest = 1e9, next = 1e9;
    Blocks b = Blocks(0.0, 0.0);
    for (int i = 0; i < 8; ++i) {
        vec3 cell = base + vec3(i & 1, (i >> 1) & 1, i >> 2);
        vec3 strewn = random_in_cell(ivec3(cell));
        float away = distance(p, cell + 0.15 + 0.7 * strewn);
        if (away < nearest) { next = nearest; nearest = away; b.tone = strewn.x; }
        else next = min(next, away);
    }
    b.gap = next - nearest;
    return b;
}

// Leans the normal by a height in metres that is only known per pixel (M. Mikkelsen,
// "Bump Mapping Unparametrized Surfaces on the GPU").
vec3 leant(vec3 n, vec3 world, float height) {
    vec3 across = dFdx(world), down = dFdy(world);
    vec3 a = cross(down, n), b = cross(n, across);
    float area = dot(across, a);
    vec3 climb = sign(area) * (dFdx(height) * a + dFdy(height) * b);
    return normalize(abs(area) * n - climb);
}

// Dark red deep down, orange where the air gets at it.
vec3 ember_light(vec3 body, float open, float tone) {
    float seconds = F.weather.z;
    float wanders = gradient_noise(body * 7.0 + vec3(0.0, seconds * 0.12, 0.0)).w;
    float breath = 0.75 + 0.25 * sin(seconds * 1.9 + tone * 6.2832 + wanders * 4.0);
    float heat = smoothstep(-0.10, 0.60, wanders) * breath;
    return mix(vec3(1.0, 0.07, 0.005), vec3(1.0, 0.30, 0.04), heat * open) * heat * heat * (open + 0.02);
}

// `share`: 0 = sound wood, 1 = alight. Returns what the embers add.
vec3 char_surface(inout Surface s, vec3 body, float share) {
    if (!CHARRED) return vec3(0.0);
    float sharp = 1.0 - smoothstep(0.35, 1.1, length(fwidth(body)) / BLOCK);
    Blocks b = blocks_at(body / BLOCK + 0.6 * gradient_noise(body * 11.0).w);
    float ragged = share + 0.35 * gradient_noise(body * 5.0).w * (1.0 - share);
    float black = share <= 0.0 ? 0.0 : smoothstep(0.12, 0.42, ragged), split = black * smoothstep(0.3, 0.6, ragged);
    float gap = 1.0 - smoothstep(0.01, 0.14, b.gap), crack = mix(MEAN_CRACK, gap, sharp) * split;

    vec3 burnt = vec3(0.012 + 0.020 * b.tone);
    float ash = split * (1.0 - crack) * smoothstep(0.1, 0.6, gradient_noise(body * 23.0).w) * (0.35 + 0.65 * max(s.normal.y, 0.0));
    burnt = mix(burnt, vec3(0.30, 0.29, 0.28), 0.4 * ash);
    s.albedo = mix(s.albedo * mix(vec3(1.0), vec3(0.45, 0.30, 0.20), smoothstep(0.0, 0.2, ragged) * step(1e-4, share)), burnt * (1.0 - 0.8 * crack), black);
    s.roughness = mix(s.roughness, mix(0.55, 1.0, max(crack, ash)), black);
    s.metallic *= 1.0 - black;
    s.occlusion *= 1.0 - 0.7 * crack;
    s.normal = leant(s.normal, s.world, 0.22 * BLOCK * smoothstep(0.0, 0.35, b.gap) * split * sharp);
    return M.nature.y * smoothstep(ALIGHT, 1.0, share) * ember_light(body, mix(MEAN_GLOW, gap * gap, sharp) * split, b.tone);
}

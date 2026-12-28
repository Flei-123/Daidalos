// Skin of a thick, wet mass: fine folds that move with it and a wet sheen. Its large shape is
// geometry (src/game/slime/). Needs lighting.glsl and gradient_noise.glsl first.

layout(constant_id = 23) const bool SLIME = false;      // set per pipeline, see ScenePassBits

const float FOLD = 0.030, WRINKLE = 0.0085;         // metres
const float CRUST_FROM = -0.5, CRUST_TO = 0.12;    // of the folds, -1..1
const float SLOWER = 0.45;                          // the wrinkles lag behind: they are the skin

// `carried` = metres along the body, less what the mass has moved. Returns the share of its
// glow that shows: the crests cool to a crust.
float slime_surface(inout Surface s, vec3 body, float carried, float share) {
    if (!SLIME) return 1.0;
    float moved = body.y - carried;
    vec3 fold_at = vec3(body.x, 0.38 * carried, body.z) / FOLD;
    vec3 wrinkle_at = vec3(body.x, 0.45 * (body.y - SLOWER * moved), body.z) / WRINKLE;
    float pixel = length(fwidth(body));
    vec4 folds = gradient_noise(fold_at), wrinkles = gradient_noise(wrinkle_at);
    vec3 lean = folds.xyz * vec3(1.0, 0.38, 1.0) * 0.16 * (1.0 - smoothstep(0.2, 0.8, pixel / FOLD)) +
                wrinkles.xyz * vec3(1.0, 0.45, 1.0) * 0.045 * (1.0 - smoothstep(0.2, 0.8, pixel / WRINKLE));
    s.normal = normalize(s.normal - lean * share);
    // the crests are a little drier than the wet valleys
    float dry = smoothstep(0.15, 0.7, folds.w + 0.4 * wrinkles.w) * share;
    s.roughness = mix(s.roughness, min(s.roughness + 0.16, 1.0), dry);
    s.albedo *= 1.0 + 0.5 * dry;
    float crust = smoothstep(CRUST_FROM, CRUST_TO, folds.w + 0.4 * wrinkles.w) * share;
    return (1.0 - crust) * (1.0 - crust);
}

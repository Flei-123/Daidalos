// A rolling ball of burning fuel, marched through a sphere of noise (docs/EFFECTS.md).
const int STEPS = 36;
const float ROLL = 2.4;         // radians per second the vortex ring turns over
const float GLARE = 4.5;        // how far past white the hottest gas goes
const float THICKNESS = 9.0;    // how fast the gas swallows what is behind it

// Gas goes up through the middle and comes down outside, like any rising hot cloud.
vec3 rolled(vec3 p, float seconds) {
    float out_ = length(p.xz);
    vec2 ring = vec2(out_ - 0.45, p.y);
    float turn = ROLL * seconds / (1.0 + 0.6 * seconds) + 0.0001;
    ring = mat2(cos(turn), -sin(turn), sin(turn), cos(turn)) * ring;
    vec2 side = out_ > 1e-4 ? p.xz / out_ : vec2(1.0, 0.0);
    return vec3(side.x * (ring.x + 0.45), ring.y, side.y * (ring.x + 0.45));
}

float billows(vec3 q) {
    float sum = abs(gradient_noise(q).w);
    sum += 0.5 * abs(gradient_noise(q * 2.1).w);
    sum += 0.25 * abs(gradient_noise(q * 4.4).w);
    return sum;
}

vec3 glow_of(float heat) {
    vec3 c = mix(vec3(0.0), vec3(0.65, 0.05, 0.0), smoothstep(0.05, 0.35, heat));
    c = mix(c, vec3(1.0, 0.34, 0.02), smoothstep(0.3, 0.6, heat));
    c = mix(c, vec3(1.0, 0.78, 0.28), smoothstep(0.6, 0.85, heat));
    return mix(c, vec3(1.0, 0.97, 0.85), smoothstep(0.85, 1.0, heat));
}

vec4 effect(Effect e) {
    float radius = e.radius * 0.95;
    vec3 from = e.eye - e.centre;
    float along = dot(from, e.ray);
    float inside = along * along - dot(from, from) + radius * radius;
    if (inside <= 0.0) return vec4(0.0);
    float near = max(-along - sqrt(inside), 0.0), far = min(-along + sqrt(inside), e.limit);
    if (far <= near) return vec4(0.0);

    float stride = (far - near) / float(STEPS);
    float at = near + stride * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 sum = vec3(0.0);
    float left = 1.0, soot = smoothstep(0.15, 0.75, e.age);
    for (int i = 0; i < STEPS && left > 0.02; ++i, at += stride) {
        vec3 p = (from + e.ray * at) / radius;
        float depth = 1.0 - length(p);
        vec3 q = rolled(p, e.seconds) * 2.6 + e.seed * 19.0 - vec3(0.0, e.seconds * 0.5, 0.0);
        float lumps = billows(q);
        float density = clamp((depth + lumps * 0.75 - 0.55) * 3.0, 0.0, 1.0) * smoothstep(0.0, 0.12, depth);
        if (density <= 0.0) continue;
        // hot in the folds between the lumps, cooling from outside in
        float heat = clamp(1.25 - lumps * 0.9 + depth * 0.5 - e.age * 1.1, 0.0, 1.0);
        vec3 smoke = vec3(0.025, 0.022, 0.02) * (1.0 + 2.0 * e.light) * (1.0 - 0.6 * depth);
        vec3 here = glow_of(heat) * (heat * heat * GLARE) + smoke * soot;
        float hidden = 1.0 - exp(-density * THICKNESS * stride / radius);
        sum += left * hidden * here;
        left *= 1.0 - hidden;
    }
    return vec4(sum, 1.0 - left);
}

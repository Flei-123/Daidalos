// A billow of concrete or earth dust, marched through a sphere of noise and lit by the
// scene (docs/EFFECTS.md). Few steps: a collapse lays dozens of these over each other.
const int STEPS = 14;
const float THICKNESS = 5.0;    // how fast the dust swallows what is behind it
const float CHURN = 0.25;       // noise cells per second the billows roll on

float billows(vec3 q) {
    return abs(gradient_noise(q).w) + 0.5 * abs(gradient_noise(q * 2.3).w);
}

vec4 effect(Effect e) {
    float radius = e.radius * 0.97;
    vec3 from = e.eye - e.centre;
    float along = dot(from, e.ray);
    float inside = along * along - dot(from, from) + radius * radius;
    if (inside <= 0.0) return vec4(0.0);
    float near = max(-along - sqrt(inside), 0.0), far = min(-along + sqrt(inside), e.limit);
    if (far <= near) return vec4(0.0);

    float stride = (far - near) / float(STEPS);
    float at = near + stride * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 sum = vec3(0.0);
    float left = 1.0;
    for (int i = 0; i < STEPS && left > 0.03; ++i, at += stride) {
        vec3 p = (from + e.ray * at) / radius;
        float depth = 1.0 - length(p);
        vec3 q = p * 2.4 + e.seed * 23.0 - vec3(0.0, e.seconds * CHURN, 0.0);
        float lumps = billows(q);
        float density = clamp((depth + lumps * 0.8 - 0.35) * 2.5, 0.0, 1.0) * smoothstep(0.0, 0.15, depth);
        if (density <= 0.0) continue;
        // lit from above, dim underneath and in the folds: what gives a cloud its body
        float shade = clamp(0.55 + 0.4 * p.y + 0.45 * (lumps - 0.45), 0.2, 1.15);
        float hidden = 1.0 - exp(-density * THICKNESS * stride / radius);
        sum += left * hidden * e.color * (vec3(0.25) + e.light) * shade;
        left *= 1.0 - hidden;
    }
    return vec4(sum, 1.0 - left);
}

// Lightning in the painted sky (include/dai_storm.h): clouds that light up from inside
// around the strike, and the bolt below them. Needs include/frame.glsl and
// gradient_noise.glsl first.

const vec3 LIGHTNING_COLOR = vec3(0.62, 0.72, 1.0);
const float BOLT_WIDTH = 0.0011;        // radians
const float BOLT_TOP = 0.42;            // sine of the height at which the clouds hide it

// Light a cloud throws towards the camera; `thick` 0..1 is how much cloud there is.
vec3 cloud_flash(vec3 dir, float thick) {
    if (F.lightning.w <= 0.0) return vec3(0.0);
    // the strike runs from the clouds to the ground: its foot says where, not how high
    vec3 source = normalize(vec3(F.lightning.x, max(F.lightning.y, 0.22), F.lightning.z));
    float beside = 1.0 - dot(dir, source);
    float near = 0.06 / (0.06 + beside), far = 0.05;
    return LIGHTNING_COLOR * F.lightning.w * (near * near + far) * mix(0.12, 1.0, thick);
}

// How far the bolt swings to the side at a height, radians.
float bolt_swing(float up, float shape, float octaves) {
    return (layered_noise(vec3(up * 9.0, shape * 71.0, 3.0), octaves, 0.62) - 0.5) * 0.30;
}

// `at` = to the side and up. The bolt runs straight between knots: measured level to a
// curve, its flat pieces would smear into bars.
float bolt_line(vec2 at, float shape, float width) {
    const float KNOT = 0.009;
    const int REACH = 3;                // knots up and down that the glow reaches
    float lowest = floor(at.y / KNOT) - float(REACH), nearest = 1.0;
    vec2 from = vec2(bolt_swing(lowest * KNOT, shape, 5.0), lowest * KNOT);
    for (int i = 1; i <= 2 * REACH + 1; ++i) {
        float up = (lowest + float(i)) * KNOT;
        vec2 to = vec2(bolt_swing(up, shape, 5.0), up), along = to - from;
        float share = clamp(dot(at - from, along) / dot(along, along), 0.0, 1.0);
        nearest = min(nearest, distance(at, from + along * share));
        from = to;
    }
    return width * width / (width * width + nearest * nearest) * smoothstep(KNOT * float(REACH), 0.0, nearest);
}

vec3 lightning_bolt(vec3 dir) {
    if (F.lightning_bolt.x <= 0.0 || dir.y < 0.0 || dir.y > BOLT_TOP) return vec3(0.0);
    vec2 ahead = normalize(F.lightning.xz + vec2(1e-6, 0.0)), way = normalize(dir.xz);
    if (dot(ahead, way) < 0.9) return vec3(0.0);
    float beside = way.x * ahead.y - way.y * ahead.x, shape = F.lightning_bolt.y;
    float width = max(BOLT_WIDTH, F.rays.z * 0.7);
    float line = bolt_line(vec2(beside, dir.y), shape, width);
    // two branches leave it on the way down and end in the air
    for (int i = 0; i < 2; ++i) {
        float leaves = mix(0.16, 0.34, fract(shape * 7.3 + float(i) * 0.43)), down = leaves - dir.y;
        if (down < 0.0 || down > 0.13) continue;
        float side = i == 0 ? 1.0 : -1.0, other = float(i) * 5.0 + 9.0;     // a way of its own, begun on the bolt
        float off = beside - bolt_swing(leaves, shape, 5.0) - side * down * 0.8 + bolt_swing(leaves + other, shape + 0.3, 5.0);
        line += 0.45 * (1.0 - down / 0.13) * bolt_line(vec2(off, dir.y + other), shape + 0.3, width * 0.7);
    }
    return (LIGHTNING_COLOR * 0.6 + 0.4) * line * F.lightning_bolt.x * smoothstep(BOLT_TOP, BOLT_TOP * 0.6, dir.y);
}

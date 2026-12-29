// How water looks from inside: what it takes from light, what it gives back, the
// dancing light on things below and the specks adrift. Needs include/frame.glsl.

struct Look {
    vec3 color, deep;       // of far water near the surface and far down
    float clarity, motes, caustics, deep_at;
};

// Water takes the colour it does not show first: red goes long before blue.
vec3 extinction(Look look) {
    vec3 tint = look.color / max(max(look.color.r, look.color.g), max(look.color.b, 1e-3));
    return (2.5 / max(look.clarity, 0.1)) * (1.25 - tint);
}

// Light that reaches `down` metres below the surface and comes our way. The small
// floor keeps water in an unlit room from being a black hole.
vec3 water_light(Look look, float down) {
    vec3 sky = F.sky_color.rgb * F.sky_color.w + F.ground_color.rgb * F.sky_color.w * 0.3;
    vec3 sun = F.sun_color.rgb * F.sun_dir.w * 0.25;
    vec3 body = mix(look.color, look.deep, clamp(down / max(look.deep_at, 0.1), 0.0, 1.0));
    return body * (sky + sun + 0.04) * exp(-max(down, 0.0) / (look.clarity * 2.0));
}

vec3 through_water(vec3 behind, Look look, float metres, float down) {
    vec3 left = exp(-extinction(look) * metres);
    return behind * left + water_light(look, down) * (1.0 - left);
}

// Bright where two moving ripple fields cross: cheap, and never repeats visibly.
float caustic_web(vec2 p, float t) {
    float sum = 0.0;
    for (int i = 0; i < 2; ++i) {
        vec2 q = p * (i == 0 ? 2.1 : 3.3) + float(i) * 4.7;
        q += 0.9 * vec2(sin(q.y * 0.83 + t * 0.9), cos(q.x * 0.71 - t * 0.7));
        sum += pow(1.0 - abs(sin(q.x) + sin(q.y)) * 0.5, 7.0);
    }
    return sum;
}

vec3 caustics_on(vec3 color, Look look, vec3 world, float down, float time) {
    float shown = look.caustics * exp(-max(down, 0.0) / 6.0) * smoothstep(0.0, 0.3, down);
    return color * (1.0 + 1.6 * shown * (caustic_web(world.xz + world.y * 0.35, time) - 0.25));
}

float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// Specks fixed in the water: one candidate per cell, asked at a few distances
// along the ray. `from`..`to` are the metres of the ray that are wet.
float specks(vec3 origin, vec3 dir, float from, float to, float time) {
    const float CELL = 0.55, RADIUS = 0.006;
    vec3 adrift = vec3(sin(time * 0.11), -0.02 * time, cos(time * 0.13)) * 0.25;
    float sum = 0.0;
    for (float s = 0.7; s < 5.0; s *= 1.55) {
        if (s < from || s > to) continue;
        vec3 cell = floor((origin + dir * s - adrift) / CELL);
        vec3 centre = (cell + 0.2 + 0.6 * vec3(hash13(cell), hash13(cell + 17.0), hash13(cell + 41.0))) * CELL + adrift;
        float along = dot(centre - origin, dir);
        if (along < from || along > to) continue;
        float aside = length(cross(centre - origin, dir));
        float seen = RADIUS * (0.6 + hash13(cell + 5.0));
        sum += smoothstep(seen, seen * 0.3, aside) * smoothstep(0.3, 1.0, along) / (1.0 + along * 0.4);
    }
    return sum;
}

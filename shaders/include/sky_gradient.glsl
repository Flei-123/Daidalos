#ifndef SKY_GRADIENT_GLSL
#define SKY_GRADIENT_GLSL
// The painted sky without its clouds and stars: what haze far away fades into.
// Needs include/frame.glsl first.

vec3 sky_gradient(vec4 stop[SKY_STOPS], float up) {
    vec3 c = stop[0].rgb;
    for (int i = 1; i < SKY_STOPS; ++i)
        c = mix(c, stop[i].rgb, clamp((up - stop[i - 1].w) / max(stop[i].w - stop[i - 1].w, 1e-5), 0.0, 1.0));
    return c;
}

// How far a direction looks towards the brightest part of the horizon.
float sky_glow(vec3 dir) {
    float ahead = dot(normalize(dir.xz + vec2(1e-6, 0.0)), F.sky_glow.xz);
    return smoothstep(F.sky_glow.y, F.sky_glow.w, ahead);
}

vec3 clear_sky(vec3 dir) {
    return mix(sky_gradient(F.sky_away, dir.y), sky_gradient(F.sky_sunward, dir.y), sky_glow(dir));
}
#endif

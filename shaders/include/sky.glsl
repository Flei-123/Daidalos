// The procedural sky along a view ray. Shared by the sky pass and everything
// that reflects it. Needs include/frame.glsl first.

vec3 sky_radiance(vec3 dir) {
    float up = dir.y;
    vec3 zenith  = F.sky_color.rgb;
    vec3 horizon = F.fog_color.rgb;
    vec3 below   = F.ground_color.rgb;

    vec3 c;
    if (up >= 0.0) c = mix(horizon, zenith, pow(clamp(up, 0.0, 1.0), 0.55));
    else           c = mix(horizon, below,  pow(clamp(-up, 0.0, 1.0), 0.35));

    // sun disc plus a soft glow, only if the sun is above the horizon; not in a
    // reflection probe, every surface has its own highlight of the sun
    if (F.reflections.z > 0.5) return c;
    float sd = max(dot(dir, normalize(F.sun_dir.xyz)), 0.0);
    c += F.sun_color.rgb * (pow(sd, 900.0) * 6.0 + pow(sd, 24.0) * 0.25) * F.sun_dir.w;
    return c;
}

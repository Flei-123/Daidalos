// The sky along a view ray, painted or photographed. Shared by the sky pass and everything
// that reflects it. Needs include/frame.glsl first.

layout(set = 0, binding = 11) uniform sampler2D uSkyPicture;    // longitude, latitude

vec3 photographed_sky(vec3 dir) {
    vec2 at = vec2(atan(dir.x, -dir.z) / 6.2831853 + 0.5 + F.sky_picture.y,
                   0.5 - asin(clamp(dir.y, -1.0, 1.0)) / 3.14159265);
    vec3 c = textureLod(uSkyPicture, at, 0.0).rgb * F.sky_picture.x;
    if (F.reflections.z < 0.5 || F.sky_picture.z <= 0.0) return c;
    // no sun in a reflection probe, see below
    return c * min(1.0, F.sky_picture.z / max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-6));
}

vec3 sky_radiance(vec3 dir) {
    if (F.sky_picture.x > 0.0) return photographed_sky(dir);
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

#ifndef SKY_GLSL
#define SKY_GLSL     // lighting.glsl brings it in, and passes without lighting use it too
// The sky along a view ray: a plain gradient, painted in detail (and kept as pictures), or photographed. Shared by the sky pass and everything
// that reflects it. Needs include/frame.glsl first.

#include "painted_sky.glsl"

layout(constant_id = 11) const bool PAINTED_SKY = false;    // set per pipeline, see ScenePassBits
layout(constant_id = 28) const bool KEPT_SKY = false;       // the same, only together with PAINTED_SKY
layout(set = 0, binding = 11) uniform sampler2DArray uSkyPicture;   // one photograph (longitude, latitude), or kept_sky.glsl

#include "kept_sky.glsl"

vec3 photographed_sky(vec3 dir, bool with_sun) {
    vec2 at = vec2(atan(dir.x, -dir.z) / 6.2831853 + 0.5 + F.sky_picture.y,
                   0.5 - asin(clamp(dir.y, -1.0, 1.0)) / 3.14159265);
    vec3 c = textureLod(uSkyPicture, vec3(at, 0.0), 0.0).rgb * F.sky_picture.x;
    if (with_sun || F.sky_picture.z <= 0.0) return c;
    return c * min(1.0, F.sky_picture.z / max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-6));
}

// What lights a surface comes without the sun: every surface has its own highlight
// of it already.
vec3 sky_radiance(vec3 dir, bool with_sun) {
    if (F.sky_picture.x > 0.0) return photographed_sky(dir, with_sun);
    if (KEPT_SKY) return kept_sky(dir);
    if (PAINTED_SKY) return painted_sky(dir);
    float up = dir.y;
    vec3 zenith  = F.sky_color.rgb;
    vec3 horizon = F.fog_color.rgb;
    vec3 below   = F.ground_color.rgb;

    vec3 c;
    if (up >= 0.0) c = mix(horizon, zenith, pow(clamp(up, 0.0, 1.0), 0.55));
    else           c = mix(horizon, below,  pow(clamp(-up, 0.0, 1.0), 0.35));

    // sun disc plus a soft glow, only if the sun is above the horizon
    if (!with_sun) return c;
    float sd = max(dot(dir, normalize(F.sun_dir.xyz)), 0.0);
    c += F.sun_color.rgb * (pow(sd, 900.0) * 6.0 + pow(sd, 24.0) * 0.25) * F.sun_dir.w;
    return c;
}

// For rough water: many facets of it share a pixel.
vec3 blurred_sky(vec3 dir) {
    return PAINTED_SKY && F.sky_picture.x <= 0.0 ? blurred_painted_sky(dir) : sky_radiance(dir, false);
}

// As the camera sees it. A reflection probe is taken without the sun.
vec3 sky_radiance(vec3 dir) { return sky_radiance(dir, F.reflections.z < 0.5); }
#endif

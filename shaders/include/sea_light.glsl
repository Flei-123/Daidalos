// How a sea looks: dark water that mirrors a blurred sky, crests that light shines
// through, foam where it was squeezed. Lamps and sun light it like any surface. Needs
// include/lighting.glsl, sea.glsl, waves.glsl and water_mirror.glsl first.

const int SKY_TAPS = 4;
const int FIRST_RIPPLE = 3;             // octaves of waves.glsl that the sea has itself
const vec3 FOAM = vec3(0.62, 0.66, 0.68);
const float FOAM_ROUGHNESS = 0.85;
const float FOAM_LATE = 1.15, FOAM_EARLY = 0.68;        // squeezing at which foam is thick, in a breeze and a hurricane
const float FOAM_GROWS = 0.8;           // of that squeezing between no foam and thick foam
const float LACE_SHARE = 0.22;           // of a surface under old foam is covered

// Threads around holes, as foam is torn into while it ages: lines where a noise crosses
// its middle. Gone at the distance where they would only flicker.
float foam_lace(vec2 rest, vec2 along, float away) {
    vec2 bent = rest + 3.5 * (texture(uRipples, rest * 0.019).xy - 0.5);
    float wide = abs(texture(uRipples, bent * 0.031).x - 0.5), fine = abs(texture(uRipples, bent.yx * 0.083 + 0.4).y - 0.5);
    float streaks = texture(uRipples, along * vec2(0.17, 0.024)).x;
    // bubbles, or the lines would run on like those of a map
    float torn = smoothstep(0.38, 0.62, texture(uRipples, rest * 0.47).x * 0.6 + texture(uRipples, rest.yx * 1.7).x * 0.4);
    float threads = (max(1.0 - wide * 7.0, 0.8 - fine * 7.0) + (streaks - 0.5) * 1.8) * (0.25 + torn);
    return mix(clamp(threads, 0.0, 1.0), LACE_SHARE, smoothstep(40.0, 160.0, away));
}

// 0..1: how closed the foam is. It lies on the water, so it is looked up where the
// water came from: thick and torn where a crest breaks, threads behind it.
float foam_at(vec2 rest, float squeezed, float away) {
    float thick = mix(FOAM_LATE, FOAM_EARLY, W.sea.y);
    float amount = clamp((squeezed - thick * (1.0 - FOAM_GROWS)) / (thick * FOAM_GROWS), 0.0, 1.0);
    if (amount <= 0.0) return 0.0;
    vec2 wind = W.waves.xy, along = vec2(dot(rest, vec2(-wind.y, wind.x)), dot(rest, wind));
    float bubbles = texture(uRipples, rest * 0.61 + 0.7).x * 0.5 + texture(uRipples, rest.yx * 2.3).y * 0.3
                    + texture(uRipples, rest * 0.13).y * 0.2;
    // far away a pixel holds the whole pattern: only its share is left
    float soft = mix(0.07, 0.4, clamp(away * 0.006, 0.0, 1.0));
    float gaps = 0.86 - 0.56 * amount;
    float fresh = smoothstep(gaps - soft, gaps + soft, bubbles) * smoothstep(0.35, 0.7, amount);
    return max(fresh, foam_lace(rest, along, away) * smoothstep(0.0, 0.45, amount) * 0.55);
}

// What rough water shows of the sky, and the share it throws of any light (a). The sky is
// blurred, so a few fixed facets do; chosen by dice they would show as a dither.
vec4 sky_in_waves(vec3 V, Waves waves) {
    const vec2 FACETS[SKY_TAPS] = vec2[SKY_TAPS](vec2(-1.3, 0.5), vec2(-0.4, -0.9), vec2(0.4, 0.9), vec2(1.3, -0.5));
    vec2 ahead = normalize(V.xz + vec2(1e-6, 0.0));
    vec4 sum = vec4(0.0);
    float all = 1e-5;
    for (int i = 0; i < SKY_TAPS; ++i) {
        vec2 slope = waves.slope + (ahead * FACETS[i].x + vec2(-ahead.y, ahead.x) * FACETS[i].y) * waves.spread;
        vec3 facet = normalize(vec3(-slope.x, 1.0, -slope.y));
        float shows = max(dot(facet, V) / facet.y, 0.0);
        vec3 dir = reflect(-V, facet);
        float share = F_Schlick(vec3(0.02), dot(facet, V)).x;
        // light that comes from below the horizon has met another wave: darker, never black
        float open = mix(0.45, 1.0, smoothstep(-0.12, 0.06, dir.y));
        vec3 light = blurred_sky(normalize(vec3(dir.x, abs(dir.y) + 0.02, dir.z))) * open;
        sum += vec4(light, 1.0) * (share * shows);
        all += shows;
    }
    return sum / all;
}

// Slopes of the waves the pixel shows, and how far the ones it cannot show scatter.
Waves sea_waves(SeaPixel p, vec3 V, float away, float strength) {
    Waves w = Waves(vec2(0.0), vec2(0.0), mat2(1.0));
    if (FINE_WATER) {
        float width = F.rays.z * away;
        w = waves_at(vWorld.xz, normalize(V.xz + vec2(1e-6, 0.0)), width, width / max(V.y, 0.03), FIRST_RIPPLE);
    }
    float hidden = p.hidden * strength * strength + dot(w.spread, w.spread) + 0.006 * F.weather.y;
    return Waves(p.climb * strength + w.slope, vec2(sqrt(0.5 * hidden)), mat2(1.0));
}

// Crests are thin: light from behind comes through them in the colour of shallow water.
vec3 light_in_crest(vec3 V, vec3 N, float up, float sunlit) {
    vec3 L = normalize(F.sun_dir.xyz);
    float thin = clamp(up / W.sea.x + 0.15, 0.0, 1.2);
    float through = pow(clamp(dot(L, -V) * 0.5 + 0.5, 0.0, 1.0), 4.0) * clamp(0.6 - 0.5 * dot(L, N), 0.0, 1.0);
    vec3 sun = F.sun_color.rgb * F.sun_dir.w * sunlit * (through * 2.0 + 0.10);
    return W.shallow.rgb * thin * (sun + 0.5 * hemisphere_light(N));
}

vec4 sea_light(float depth) {
    float away = length(F.cam_pos.xyz - vWorld), strength = sea_strength(vRest);
    vec3 V = (F.cam_pos.xyz - vWorld) / away;
    SeaPixel pixel = sea_pixel(vRest);
    Waves waves = sea_waves(pixel, V, away, strength);
    vec3 N = normalize(vec3(-waves.slope.x, 1.0, -waves.slope.y));
    float foam = foam_at(vRest, pixel.squeezed * strength, away);

    Surface s;
    s.world = vWorld;
    s.normal = N;
    s.albedo = mix(mix(W.shallow.rgb, W.deep.rgb, clamp(depth / W.surface.y, 0.0, 1.0)), FOAM, foam);
    s.metallic = 0.0;
    s.roughness = mix(clamp(sqrt(1.41 * waves.spread.x + 0.02), 0.12, 0.7), FOAM_ROUGHNESS, foam);
    s.occlusion = 1.0;
    s.light_map = NO_LIGHT_MAP;
    s.transparency = s.translucency = 0.0;

    float sunlit;
    vec3 color = lit_directly(s, V, max(dot(N, V), 0.02), vec3(0.02), ambient_light(s), 0, sunlit);
    if (F.cam_pos.w > 1.5) return vec4(vec3(sunlit), 1.0);
    color += light_in_crest(V, N, vWorld.y - W.surface.x, sunlit) * (1.0 - foam);

    vec4 mirrored = W.sea.w < 1.0 || !FINE_WATER ? sky_in_waves(V, waves) : vec4(0.0);
    if (FINE_WATER && W.sea.w > 0.0) mirrored = mix(mirrored, lake_reflection(V, waves), W.sea.w);
    mirrored *= 1.0 - foam;
    color = color * (1.0 - mirrored.a) + mirrored.rgb;

    float edge = smoothstep(0.0, W.surface.z, depth);
    float alpha = edge * mix(0.45, 1.0, clamp(depth / W.surface.y, 0.0, 1.0));
    alpha = max(alpha, foam * edge);
    return vec4(apply_fog(color * alpha, vWorld, alpha), alpha);
}

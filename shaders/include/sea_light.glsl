// How a sea looks: dark water that mirrors a blurred sky, crests that light shines
// through, foam where it was squeezed. Lamps and sun light it like any surface. Needs
// include/lighting.glsl, sea.glsl, waves.glsl and water_mirror.glsl first.

const int SKY_TAPS = 4;
const int FIRST_RIPPLE = 3;             // octaves of waves.glsl that the sea has itself
const vec3 FOAM = vec3(0.42, 0.45, 0.47);         // full of holes: darker than fresh white
const float FOAM_ROUGHNESS = 0.85;
const float FOAM_LATE = 1.15, FOAM_EARLY = 0.68;        // squeezing at which foam is thick, in a breeze and a hurricane
const float FOAM_GROWS = 0.8;           // of that squeezing between no foam and thick foam
const float NET = 3.1, FINE_NET = 0.9;  // metres between the holes in old foam
const float FROTH = 0.38, FROTH_HOLES = 0.75;   // metres between the bubbles in it, and how far they open it

// 0 on the border between cells, about 1 in the middle of a large one: foam that ages is
// a net around growing holes.
float foam_net(vec2 at) {
    ivec2 cell = ivec2(floor(at));
    vec2 nearest = vec2(8.0);           // squares: of the nearest middle and the next
    for (int i = 0; i < 9; ++i) {
        ivec2 there = cell + ivec2(i % 3, i / 3) - 1;
        vec2 way = vec2(there) + random_in_cell(ivec3(there, 5)).xy - at;
        float d = dot(way, way);
        nearest = d < nearest.x ? vec2(d, nearest.x) : vec2(nearest.x, min(nearest.y, d));
    }
    return sqrt(nearest.y) - sqrt(nearest.x);
}

// Share of the net's borders, `wide`, that a pixel shows; `pixel` in the same unit. Far
// away only the share is left, and the search for the net is saved.
float foam_thread(vec2 at, float wide, float pixel) {
    float share = min(wide * 1.6, 1.0);
    if (pixel >= 1.2) return share;
    float soft = 0.06 + 0.5 * wide + pixel;
    float seen = 1.0 - smoothstep(wide - soft, wide + soft, foam_net(at));
    return mix(seen, share, smoothstep(0.35, 1.2, pixel));
}

// Bubbles, for foam next to the eye; from where a pixel hides them the search is saved.
float froth_at(vec2 at, float amount, float pixel) {
    float seen = 1.0 - smoothstep(0.25, 0.9, pixel / FROTH);
    if (seen <= 0.0) return 1.0;
    float open = 1.0 - foam_thread(at / FROTH, 0.12 + 0.3 * amount, pixel / FROTH);
    return 1.0 - seen * FROTH_HOLES * (1.0 - 0.45 * amount) * open;
}

// 0..1: how closed the foam is. It lies on the water, so it is looked up where the
// water came from: closed where a crest breaks, a net drawn out by the wind behind it.
float foam_at(vec2 rest, float squeezed) {
    float pixel = length(fwidth(rest));         // before any return: neighbours are asked
    float thick = mix(FOAM_LATE, FOAM_EARLY, W.sea.y);
    float amount = clamp((squeezed - thick * (1.0 - FOAM_GROWS)) / (thick * FOAM_GROWS), 0.0, 1.0);
    if (amount <= 0.0) return 0.0;
    vec2 wind = W.waves.xy, along = vec2(dot(rest, vec2(-wind.y, wind.x)), dot(rest, wind) * 0.55);
    float streaks = 0.5 + 0.5 * gradient_noise(vec3(along * vec2(0.16, 0.05), 2.0)).w;
    amount = clamp(amount * (0.35 + 1.3 * streaks), 0.0, 1.0);
    vec2 bent = along + 0.9 * vec2(gradient_noise(vec3(along * 0.45, 7.0)).w, gradient_noise(vec3(along * 0.45, 9.0)).w);
    float coarse = foam_thread(bent / NET, amount * amount * 1.1, pixel / NET);
    float fine = foam_thread(bent / FINE_NET, amount * 0.75, pixel / FINE_NET);
    float closed = min(coarse * (0.35 + 0.65 * fine) + fine * smoothstep(0.35, 0.9, amount) * 0.8, 1.0) * froth_at(bent, amount, pixel);
    float bubbles = texture(uRipples, rest * 0.83).x * 0.5 + texture(uRipples, rest.yx * 2.9).y * 0.5;
    return clamp(closed + (bubbles - 0.5) * 1.6 * closed * (1.3 - closed), 0.0, 1.0) * smoothstep(0.0, 0.25, amount);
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
    float foam = foam_at(vRest, pixel.squeezed * strength);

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

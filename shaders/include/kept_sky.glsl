// The clouds of the painted sky as pictures (src/rhi_vulkan_kept_sky.cpp): to work them out
// anew for every pixel, and for every wet surface that mirrors them, took two thirds of a
// frame on a small GPU. Two pictures are shown, one fading into the next, while a third is
// painted. Needs include/painted_sky.glsl first.
//
// Across: all the way round. Down: the root of the height, so the horizon gets most rows.

const float ROUND = 6.2831853;

vec2 kept_place(vec3 dir) { return vec2(atan(dir.x, -dir.z) / ROUND + 0.5, sqrt(clamp(dir.y, 0.0, 1.0))); }

vec3 kept_direction(vec2 at) {
    float up = at.y * at.y, turn = (at.x - 0.5) * ROUND, level = sqrt(max(1.0 - up * up, 0.0));
    return vec3(sin(turn) * level, up, -cos(turn) * level);
}

// Where the cloud now seen along `dir` was before the wind moved its layer by `moved`:
// the inverse of the projection in cloud_cover().
vec3 before_the_wind(vec3 dir, vec2 moved) {
    vec2 layer = vec2(dir.x, -dir.z) / (max(dir.y, 0.0) + CLOUD_BASE) + moved;
    float wide = dot(layer, layer) + 1.0;
    float height = (CLOUD_BASE + sqrt(CLOUD_BASE * CLOUD_BASE + wide * (1.0 - CLOUD_BASE * CLOUD_BASE))) / wide;
    return vec3(layer.x * height, height - CLOUD_BASE, -layer.y * height);
}

// rgb = light of clouds and air, a = how much cloud there is
vec4 kept_clouds(vec3 dir) {
    vec4 from = textureLod(uSkyPicture, vec3(kept_place(before_the_wind(dir, F.kept_moved.xy)), F.kept_sky.x), 0.0);
    vec4 to = textureLod(uSkyPicture, vec3(kept_place(before_the_wind(dir, F.kept_moved.zw)), F.kept_sky.y), 0.0);
    return mix(from, to, F.kept_sky.z);
}

vec3 kept_sky(vec3 dir) {
    vec4 seen = kept_clouds(dir);
    return seen.rgb + cloud_flash(dir, seen.a);
}

// Only the sky itself shows stars: what mirrors them blurs them away.
vec3 kept_starlight(vec3 dir) {
    if (F.sky_stars.x <= 0.0 || dir.y <= F.sky_stars.y) return vec3(0.0);
    float open = 1.0 - min(kept_clouds(dir).a / 0.6, 1.0);
    return open > 0.0 ? starlight(dir) * (open * open) : vec3(0.0);
}

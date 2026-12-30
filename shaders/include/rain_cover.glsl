// What stands under open sky: a depth picture of the scene from straight above
// (src/rhi_vulkan_weather.cpp). Needs include/frame.glsl first.

layout(set = 0, binding = 12) uniform sampler2DArrayShadow uRainCover;

// 1 = rain gets there, 0 = something is above it.
float open_to_sky(vec3 world) {
    const float CLEARANCE = 0.0006;     // about 7 cm, the relief of a road
    vec4 seen = F.rain_viewproj * vec4(world, 1.0);
    if (seen.w <= 0.0) return 1.0;          // no cover drawn: the matrix is all zero
    vec3 p = vec3(seen.xy * 0.5 + 0.5, seen.z);
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    // drops drift: the edge of the dry patch below a roof is a hand wide
    float texel = 1.0 / float(textureSize(uRainCover, 0).x), sum = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 beside = vec2(i & 1, i >> 1) * 3.0 - 1.5;
        sum += textureGrad(uRainCover, vec4(p.xy + beside * texel, 0.0, p.z + CLEARANCE), vec2(0.0), vec2(0.0));
    }
    return sum * 0.25;
}

// Reading one level of a pyramid of halved pictures by its own pixels, without
// reaching into the other view of a split screen.

layout(set = 1, binding = 0) uniform sampler2D uSource;

layout(push_constant) uniform Push {
    vec4 view;       // in pixels of the full frame
    vec4 settings;   // x = divisor of the source, y, z = see the shader
} P;

vec3 source(vec2 pixel) {
    vec2 low = floor(P.view.xy / P.settings.x) + 0.5, high = ceil((P.view.xy + P.view.zw) / P.settings.x) - 0.5;
    return texture(uSource, clamp(pixel, low, max(low, high)) / vec2(textureSize(uSource, 0))).rgb;
}

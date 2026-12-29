#version 450
// The longest way in a block of the picture: over the pixels of a tile, then over the
// tiles around each of them, so that a pixel learns what may be smeared over it.

layout(set = 1, binding = 0) uniform sampler2D uWays;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = pixels read along a side, y = pixels from one block to the next, z = how far
                     // the first lies before the block
} P;

layout(location = 0) out vec2 outWay;

void main() {
    ivec2 size = textureSize(uWays, 0), first = ivec2(gl_FragCoord.xy) * int(P.settings.y) - int(P.settings.z);
    vec2 longest = vec2(0.0);
    for (int y = 0; y < int(P.settings.x); ++y) for (int x = 0; x < int(P.settings.x); ++x) {
        vec2 way = texelFetch(uWays, clamp(first + ivec2(x, y), ivec2(0), size - 1), 0).xy;
        if (dot(way, way) > dot(longest, longest)) longest = way;
    }
    outWay = longest;
}

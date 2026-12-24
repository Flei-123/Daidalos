// What the averaged picture keeps besides its colours: how near the scene stood,
// so that the next frame can tell when something has moved away. Kept as one
// minus depth, which a half float holds as precisely in the distance as close by.
// Negative where something else stands in front of that within the same pixels.
// Needs include/screen_effect.glsl first.

const float ALMOST_NOTHING = 1e-6;     // the sky, which could not be negative otherwise
const float IN_FRONT = 1.05;

vec2 inside_view(vec2 pixel, vec4 view) { return clamp(pixel, view.xy + 0.5, view.xy + view.zw - 0.5); }

// The FARTHEST surface within one pixel: a wire that the shifted camera hits
// only now and then must not count as something that comes and goes. `nearest`
// returns the closest one, as pixel and depth.
float standing_here(sampler2D depth, vec2 at, vec4 view, out vec3 nearest) {
    float farthest = 0.0;
    nearest = vec3(at, 2.0);
    for (int i = 0; i < 9; ++i) {
        vec2 pixel = inside_view(at + vec2(i % 3 - 1, i / 3 - 1), view);
        float d = texelFetch(depth, ivec2(pixel), 0).r;
        farthest = max(farthest, d);
        if (d < nearest.z) nearest = vec3(pixel, d);
    }
    float kept = max(1.0 - farthest, ALMOST_NOTHING);
    return 1.0 - nearest.z > kept * IN_FRONT ? -kept : kept;
}

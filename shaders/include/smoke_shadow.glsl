// How much of the sun is left behind the smoke of the particles. The picture
// (smoke_shadow.frag) looks at the smoke from the sun; its four channels hold the
// smoke of the first quarter of the way through all of it, of the first half and so
// on, so smoke shades what stands in it as well as what lies behind. Needs
// include/frame.glsl first.

#include "depth.glsl"

layout(constant_id = 18) const bool SMOKE_SHADOW = false;   // set per pipeline, see ScenePassBits
layout(set = 0, binding = 15) uniform sampler2D uSmoke;

const float SMOKE_SLICES = 4.0;
const float LEAST_SUN = 0.12;       // smoke hands light on: behind it, it is never night

float smoke_shadow(vec3 world) {
    vec4 seen = F.smoke_viewproj * vec4(world, 1.0);
    vec2 at = seen.xy * 0.5 + 0.5;
    float way = NEAR_DEPTH - seen.z;        // from the sun's side of the box
    // without smoke the matrix is all zero
    if (seen.w <= 0.0 || way <= 0.0 || any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return 1.0;
    vec4 until = textureLod(uSmoke, at, 0.0);
    float slice = min(way, 1.0) * SMOKE_SLICES;
    vec4 share = clamp(vec4(slice) - vec4(0.0, 1.0, 2.0, 3.0), 0.0, 1.0);
    float depth = dot(share, vec4(until.x, until.yzw - until.xyz));
    return max(exp(-depth), LEAST_SUN);
}

// Shared by the passes that read the scene's depth. Pixels are those of the
// full size frame; `view` is the rectangle the camera was drawn into, which in
// the editor is only a part of it. Needs include/frame.glsl first.

#include "noise.glsl"
#include "depth.glsl"

vec2 ndc_of_pixel(vec2 pixel, vec4 view) { return (pixel - view.xy) / view.zw * 2.0 - 1.0; }
vec2 pixel_of_ndc(vec2 ndc, vec4 view) { return (ndc * 0.5 + 0.5) * view.zw + view.xy; }

vec3 world_at(vec2 pixel, float depth, vec4 view) {
    vec4 h = F.invviewproj * vec4(ndc_of_pixel(pixel, view), depth, 1.0);
    return h.xyz / h.w;
}

// Towards the camera; also right for an orthographic one, which has no eye.
vec3 view_direction(vec2 pixel, vec4 view) {
    return normalize(world_at(pixel, NEAR_DEPTH, view) - world_at(pixel, FAR_DEPTH, view));
}

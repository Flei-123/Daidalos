#version 450
#extension GL_GOOGLE_include_directive : require
// Paints a part of a picture of the sky (include/kept_sky.glsl). All parts of a picture show
// the clouds of the same moment.

layout(location = 0) in vec2 vUv;

#include "include/frame.glsl"
#include "include/sky.glsl"

layout(push_constant) uniform Part {
    vec4 clouds;        // F.cloud_shape when the picture was begun
    vec4 area;          // xy = begin, zw = size of this part, 0..1
    vec4 sun;           // xyz = way to it when the picture was begun, w = angle a texel is wide
} P;

layout(location = 0) out vec4 outSky;

void main() {
    cloud_shape = P.clouds;
    cloud_sun = P.sun.xyz;
    sky_pixel = P.sun.w;
    heap_steps = 20;            // kept, the noise that hides the steps would stand still
    Clouds c = painted_clouds(kept_direction(P.area.xy + vUv * P.area.zw));
    outSky = vec4(c.light, c.thick);
}

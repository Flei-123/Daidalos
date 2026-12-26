#version 450
#extension GL_GOOGLE_include_directive : require
// Casters that are not whole: cut out by their map, or giving way to another level
// of detail. The shadow filter averages the texels, so a share of them is a share of
// the shadow. The pattern stays from picture to picture, or no map with a wood in it
// could ever be kept (vk_shadow_maps_record), and it lies still in the world: one
// that moved with the map would crawl over the ground under a moving camera.

layout(location = 0) flat in uint vFlags;
layout(location = 1) in vec2 vUV;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec3 vNormal;
layout(location = 4) flat in vec2 vStill;      // the texel at the world's origin

#include "include/frame.glsl"
#include "include/material.glsl"
#include "include/surface_maps.glsl"
#include "include/cut_out.glsl"

// As coarse as a texel is large on the map, whichever way the surface lies: what a card
// seen from its edge would blur, the filter over the texels blurs anyway, and reading
// it once is several times cheaper than along the slope.
MapPlace evenly_read(vec2 uv) {
    float wide = max(sqrt(abs(determinant(mat2(dFdx(uv), dFdy(uv))))), 1e-6);   // no slope at all has no level
    return map_place(uv, vec2(wide, 0.0), vec2(0.0, wide));
}

void main() {
    float alpha = 1.0;
    if (MAPS) alpha = TRIPLANAR ? read_map(uBaseColor, tri_places(normalize(vNormal), vWorld)).a
                                : read_place(uBaseColor, evenly_read(vUV)).a;
    if ((samples_left(vFlags, alpha, gl_FragCoord.xy - vStill, 0.0) & 1) == 0) discard;
}

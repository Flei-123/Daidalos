#version 450
#extension GL_GOOGLE_include_directive : require
// Daidalos surface shader: glTF 2.0 metallic-roughness, one model for
// everything. Maps (base colour, ORM, normal, emissive, detail), Cook-Torrance
// GGX specular, ambient light, reflections, shadow map, fog. Output is linear HDR.
//
// No node graph on purpose. A material is DATA - which is what makes the
// Blender -> engine round trip boring instead of a baking session.

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec2 vMat;            // instance roughness, instance emissive
layout(location = 4) flat in uint vFlags;
layout(location = 5) in vec2 vUV;
layout(location = 6) in vec3 vLightMap;       // uv and page, or NO_LIGHT_MAP
layout(location = 7) in vec3 vBody;           // metres on the body, if CHARRED

#include "include/frame.glsl"
#include "include/lighting.glsl"

#include "include/material.glsl"

layout(location = 0) out vec4 outColor;
#include "include/charred.glsl"
#include "include/wet.glsl"

layout(constant_id = 16) const bool ONLY_HOLES = false;     // set per pipeline, see ScenePassBits
#include "include/cut_out.glsl"

const uint FLAG_CHECKER = 2u;
#include "include/surface_maps.glsl"

void main() {
    // The geometric normal decides the projection's blend, so it is needed
    // before the normal map - the map must not steer its own projection.
    vec3 gN = normalize(vNormal);
    MapPlace place;
    TriPlaces places;
    if (MAPS) {
        if (TRIPLANAR) places = tri_places(gN, vWorld);
        else     place = map_place(vUV);
    }

    vec4 base = vec4(M.base_color.rgb * vColor, 1.0);       // w is the cutoff, not an alpha
    if (MAPS)
        base *= TRIPLANAR ? read_map(uBaseColor, places) : read_map(uBaseColor, place);
    int seen = samples_left(vFlags, base.a, gl_FragCoord.xy, F.quality.w);
    if (seen == 0) discard;
    gl_SampleMask[0] = seen;
    if (ONLY_HOLES) return;
    if (MAPS && M.detail.y > 0.0) base.rgb *= TRIPLANAR ? detail_brightness(places) : place.detail.z;

    if ((vFlags & FLAG_CHECKER) != 0u) {
        vec2  c = vWorld.xz * 0.25;
        float f = max(fwidth(c.x), fwidth(c.y));
        float k = mod(floor(c.x) + floor(c.y), 2.0);
        base.rgb *= mix(mix(0.68, 1.0, k), 0.84, clamp(f * 2.2, 0.0, 1.0));
    }

    float metallic  = M.scalars.x;
    float roughness = M.scalars.y * clamp(vMat.x, 0.02, 4.0);
    float occlusion = 1.0;
    float charred = M.burnt.x;
    if (MAPS) {
        vec4 orm = TRIPLANAR ? read_map(uORM, places) : read_map(uORM, place);
        charred *= orm.a;
        occlusion = mix(1.0, orm.r, M.extra.x);
        roughness *= orm.g;
        metallic  *= orm.b;
    }
    roughness = clamp(roughness, 0.045, 1.0);
    metallic  = clamp(metallic, 0.0, 1.0);

    vec3 N = gN;
    if (MAPS && (M.extra.z > 0.5 || M.detail.y > 0.0))
        N = TRIPLANAR ? tri_normal(gN, places) : uv_normal(gN, vWorld, place);
    if (PATTERN && M.detail.w > 0.0) N = stray_normal(N, normalize(F.cam_pos.xyz - vWorld), M.detail.w, gl_FragCoord.xy, F.quality.w);
    Surface s;
    s.world = vWorld;
    s.normal = N;
    s.albedo = base.rgb;
    s.metallic = metallic;
    s.roughness = roughness;
    s.occlusion = occlusion;
    s.light_map = vLightMap;
    s.transparency = M.scalars.w;
    s.translucency = GLASS ? 0.0 : M.tri.w;
    vec3 embers = char_surface(s, vBody, charred);
    make_wet(s, gN);
    widen_gloss(s);
    float sh;
    vec3 color = light_surface(s, sh);

    vec3 emissive = M.emissive.rgb;
    if (MAPS && any(greaterThan(emissive, vec3(0.0))))
        emissive *= (TRIPLANAR ? read_map(uEmissive, places) : read_map(uEmissive, place)).rgb;
    if (GLASS) {
        // light that runs inside a plate leaves where it bends: at bevels and side walls
        float facing = dot(gN, normalize(F.cam_pos.xyz - vWorld));
        emissive *= mix(1.0, 1.0 - facing * facing, M.tri.w);
    }
    emissive *= 1.0 + clamp(vMat.y, -1.0, 0.0);              // dai_scene_set_power
    color += emissive + embers;
    color = mix(color, base.rgb, clamp(vMat.y, 0.0, 1.0));      // per instance emissive tint

    float cover = 1.0 - passing_light(s);
    color = apply_fog(color, vWorld, cover);

    // DAI_DEBUG_SHADOW=1 paints the raw shadow term: white = lit, black =
    // occluded. A uniformly white frame means the shadow map never got written.
    if (F.cam_pos.w > 1.5) { outColor = vec4(vec3(sh), 1.0); return; }

    outColor = vec4(color, cover);
}

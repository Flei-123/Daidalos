#version 460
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
layout(location = 7) in vec3 vBody;           // metres on the body, if CHARRED, WORN or SLIME
layout(location = 9) flat in uint vOwn;       // see mesh.vert

#include "include/frame.glsl"
#include "include/lighting.glsl"

#include "include/material.glsl"

// The second is what glass leaves of the light behind it, see Blend::Filtered.
layout(location = 0, index = 0) out vec4 outColor;
layout(location = 0, index = 1) out vec4 outPassed;
#include "include/charred.glsl"
#include "include/slime.glsl"
#include "include/living_surface.glsl"
#include "include/decals.glsl"
#include "include/wet.glsl"
#include "include/behind_glass.glsl"
#include "include/glass_wear.glsl"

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
    float charred = GLASS ? 0.0 : M.nature.x;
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
    make_living(s, vBody, vUV, GLASS ? 0.0 : M.nature.w);
    vec3 embers = char_surface(s, vBody, charred);
    float glowing = slime_surface(s, vBody, vUV.y, M.nature.z);
    float lens = wear_glass(s, vBody, vWorld, gN, vOwn);
    float frosted = s.roughness;    // before the marks that lie on it: dirt covers glass, it does not frost it
    lay_decals(s, gN, vOwn >> 16);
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
    color += emissive * glowing + embers;
    color = mix(color, base.rgb, clamp(vMat.y, 0.0, 1.0));      // per instance emissive tint

    vec3 through = vec3(0.0), passed = vec3(passing_light(s));
    if (GLASS) {
        vec3 to_eye = normalize(F.cam_pos.xyz - vWorld);
        through = way_through(s.normal, to_eye, M.nature.x + lens, M.nature.y);
        passed *= left_by_tint(base.rgb, length(through) * M.nature.x / max(M.nature.x + lens, 1e-6));
    }
    float cover = 1.0 - passed.g;
    color = apply_fog(color, vWorld, cover);

    // DAI_DEBUG_SHADOW=1 paints the raw shadow term: white = lit, black =
    // occluded. A uniformly white frame means the shadow map never got written.
    if (F.cam_pos.w > 1.5) { outColor = vec4(vec3(sh), 1.0); return; }

    if (BENDS) {
        color += passed * scene_behind(s, through, frosted);
        passed = vec3(0.0);
        cover = 1.0;
    }
    outColor = vec4(color, cover);
    if (GLASS) outPassed = vec4(passed, 1.0 - cover);
}

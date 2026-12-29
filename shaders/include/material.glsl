// A material as the fragment stages see it: MaterialPush in src/rhi_vulkan.hpp and the
// maps of set 1.
layout(set = 1, binding = 0) uniform sampler2D uBaseColor;
layout(set = 1, binding = 1) uniform sampler2D uORM;        // occlusion / roughness / metallic
layout(set = 1, binding = 2) uniform sampler2D uNormal;
layout(set = 1, binding = 3) uniform sampler2D uEmissive;
layout(set = 1, binding = 4) uniform sampler2D uDetail;     // lean x, lean y, brightness; 0.5 = none

layout(push_constant) uniform Mat {
    vec4 base_color;   // rgb, w = alpha cutoff
    vec4 emissive;     // rgb, w = flags
    vec4 scalars;      // metallic, roughness, normal strength, transparency
    vec4 extra;        // occlusion strength, has maps (see MAPS), has_normal_map, shadow view
    vec4 uv;           // tiling xy, offset zw - applied in the vertex stage
    vec4 tri;          // triplanar: on (see TRIPLANAR), 1/metres per repeat, blend sharpness; share of emissive at the rim (glass) or translucency (the rest)
    vec4 detail;       // detail map: repeats per repeat, strength; anti-tiling on (see ANTI_TILING); foliage: how far normals stray
    vec4 nature;       // glass: metres thick, refractive index, cracks 0..1, drops 0..1
                       // the rest: charred 0..1, brightness of the embers, slime 0..1, dai_nature + moisture / 2
} M;

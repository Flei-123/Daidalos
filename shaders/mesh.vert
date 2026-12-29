#version 450
#extension GL_GOOGLE_include_directive : require
// Daidalos mesh vertex stage.
//
// Instanced: the mesh is a unit shape, the instance carries position,
// rotation (quaternion), per axis scale and material. Capsules additionally
// push their cap vertices apart along Y by inCap * param, so one mesh serves
// every capsule proportion without a rebuild.

layout(location = 0) in vec3  inPos;
layout(location = 1) in vec3  inNrm;
layout(location = 2) in float inCap;
layout(location = 3) in vec2  inUV;

layout(location = 4) in vec3  iPos;
layout(location = 5) in vec4  iRot;
layout(location = 6) in vec3  iScale;
layout(location = 7) in vec3  iColor;
layout(location = 8) in vec3  iMat;     // capsule param, roughness, emissive
layout(location = 9) in uint  iFlags;
layout(location = 10) in uvec4 inJoints;
layout(location = 11) in vec4  inWeights;
layout(location = 12) in uvec3 iSkin;      // first joint matrix, joint count, 1 + first weight of its face
layout(location = 13) in vec4  iUV;        // xy = tiling override (0,0 = use material), zw = offset
layout(location = 14) in uint  iLightMap;  // 1 + its rectangle, 0 = none
layout(location = 15) in uint  iOwn;       // cracks and drops, a byte each, then the group of its decals

#include "include/frame.glsl"

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vColor;
layout(location = 2) out vec3 vWorld;
layout(location = 3) out vec2 vMat;          // roughness, emissive
layout(location = 4) flat out uint vFlags;
layout(location = 5) out vec2 vUV;
layout(location = 6) out vec3 vLightMap;     // uv and page, page -1 = none
layout(location = 7) out vec3 vBody;         // metres on the body, however it turns and bends
layout(location = 9) flat out uint vOwn;     // iOwn

layout(constant_id = 19) const bool CHARRED = false;    // set per pipeline, see ScenePassBits
layout(constant_id = 23) const bool WORN = false;
layout(constant_id = 24) const bool SLIME = false;
#include "include/nature.glsl"

// The depth pass and the lighting pass are two pipelines: without this the same
// vertex may land a rounding error apart, and the surface flickers.
invariant gl_Position;

layout(push_constant) uniform Mat {
    vec4 base_color;
    vec4 emissive;
    vec4 scalars;      // metallic, roughness, normal strength, unused
    vec4 extra;
    vec4 uv;           // tiling xy, offset zw
    vec4 tri;          // triplanar on, 1/metres, blend sharpness, unused
    vec4 detail;       // read by the fragment stage
} M;

#include "include/figure.glsl"

#include "include/light_rects.glsl"

vec3 rotq(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
    Posed posed = posed_vertex(inPos, inNrm, iSkin);
    vec3 local = posed.position * iScale + shaft(iMat.x);
    vec3 world = rotq(iRot, local) + iPos;

    // normals must not be scaled like positions - divide by the scale
    vec3 n = posed.normal / max(abs(iScale), vec3(1e-6));
    vNormal = normalize(rotq(iRot, n));
    vColor  = iColor;
    vWorld  = world;
    vBody   = CHARRED || WORN || SLIME || LIVING ? inPos * iScale : vec3(0.0);
    vOwn    = iOwn;
    vMat    = iMat.yz;
    vFlags  = iFlags;
    // Tiling: the instance wins when it says anything, otherwise the material.
    // Offset: both are applied, so one material can define the tiling for a
    // hundred conveyor belts while each belt scrolls at its own phase.
    vec2 tiling = (iUV.x != 0.0 || iUV.y != 0.0) ? iUV.xy : M.uv.xy;
    vUV     = inUV * tiling + M.uv.zw + iUV.zw;

    vLightMap = vec3(0.0, 0.0, -1.0);
    if (iLightMap != 0u) {      // such a mesh never bends, its weights are the second UV set
        LightRect at = gLightRects.rect[iLightMap - 1u];
        vLightMap = vec3(inWeights.xy * at.scale + at.offset, at.page.x);
    }

    gl_Position = F.viewproj * vec4(world, 1.0);
}

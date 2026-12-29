// From the vertex as stored to the vertex as posed: first the shapes of the face, then
// the joints. For every pass that draws meshes, or its shadow parts from the body.
// Needs inJoints, inWeights, inCap, iSkin.

#include "nature.glsl"
#include "dual_quaternion.glsl"

layout(constant_id = 26) const bool FACE = false;      // set per pipeline, see ScenePassBits

layout(set = 0, binding = 2) readonly buffer Joints { mat4 joint[]; } J;

// What a shape does to one vertex, packed by src/rhi_vulkan_morphs.cpp: halves of
// move and turn, then the shape and how many entries of this vertex follow.
layout(std430, set = 0, binding = 21) readonly buffer Morphs { uvec4 entry[]; } gMorphs;
layout(std430, set = 0, binding = 22) readonly buffer Faces { float weight[]; } gFaces;

struct Posed { vec3 position, normal; };

// A mesh with shapes has no use for the shaft of a capsule: inCap is 1 + the first
// entry of the vertex there.
void add_shapes(inout Posed v) {
    if (iSkin.z == 0u || inCap < 0.5) return;
    uint at = uint(inCap + 0.5) - 1u;
    vec3 turn = vec3(0.0);
    for (uint left = 1u; left > 0u; ++at) {
        uvec4 e = gMorphs.entry[at];
        left = e.w >> 16;
        float weight = gFaces.weight[iSkin.z - 1u + (e.w & 0xFFFFu)];
        if (weight == 0.0) continue;
        vec2 middle = unpackHalf2x16(e.y);
        v.position += weight * vec3(unpackHalf2x16(e.x), middle.x);
        turn += weight * vec3(middle.y, unpackHalf2x16(e.z));
    }
    v.normal += turn;
}

// Linear blend skinning. Four influences, weights normalised by the exporter.
// A vertex with no weights leaves the matrix at identity, so skinned and rigid
// meshes share one pipeline.
mat4 skin_matrix() {
    if (iSkin.y == 0u) return mat4(1.0);
    float w = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (w <= 0.0001) return mat4(1.0);
    mat4 m = J.joint[iSkin.x + min(inJoints.x, iSkin.y - 1u)] * inWeights.x
           + J.joint[iSkin.x + min(inJoints.y, iSkin.y - 1u)] * inWeights.y
           + J.joint[iSkin.x + min(inJoints.z, iSkin.y - 1u)] * inWeights.z
           + J.joint[iSkin.x + min(inJoints.w, iSkin.y - 1u)] * inWeights.w;
    return m / w;
}

// People: joints that keep their girth.
Posed limb_vertex(Posed v) {
    float w = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (w <= 0.0001) return v;
    DualQuat sum = DualQuat(vec4(0.0), vec4(0.0));
    for (int i = 0; i < 4; ++i) mix_in(sum, J.joint[iSkin.x + min(inJoints[i], iSkin.y - 1u)], inWeights[i]);
    float len = length(sum.turn);
    sum.turn /= len;
    sum.shift /= len;
    return Posed(moved(sum, v.position), turned(sum, v.normal));
}

Posed posed_vertex(vec3 position, vec3 normal) {
    Posed v = Posed(position, normal);
    if (FACE) add_shapes(v);
    if (iSkin.y == 0u) return v;
    if (LIVING) return limb_vertex(v);
    mat4 skin = skin_matrix();
    return Posed((skin * vec4(v.position, 1.0)).xyz, mat3(skin) * v.normal);
}

// The shaft of a capsule, along its own axis.
vec3 shaft(float half_height) {
    return FACE ? vec3(0.0) : vec3(0.0, inCap * half_height, 0.0);
}

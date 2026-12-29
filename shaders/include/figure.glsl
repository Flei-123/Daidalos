// From the vertex as stored to the vertex as posed: first the shapes of the face, then
// the joints. For every pass that draws meshes, or its shadow parts from the body.
// Needs inJoints, inWeights, inCap. `skin`: first joint matrix, joint count, 1 + the
// first weight of the face.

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
void add_shapes(inout Posed v, uint face) {
    if (face == 0u || inCap < 0.5) return;
    uint at = uint(inCap + 0.5) - 1u;
    vec3 turn = vec3(0.0);
    for (uint left = 1u; left > 0u; ++at) {
        uvec4 e = gMorphs.entry[at];
        left = e.w >> 16;
        float weight = gFaces.weight[face - 1u + (e.w & 0xFFFFu)];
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
mat4 skin_matrix(uvec3 skin) {
    if (skin.y == 0u) return mat4(1.0);
    float w = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (w <= 0.0001) return mat4(1.0);
    mat4 m = J.joint[skin.x + min(inJoints.x, skin.y - 1u)] * inWeights.x
           + J.joint[skin.x + min(inJoints.y, skin.y - 1u)] * inWeights.y
           + J.joint[skin.x + min(inJoints.z, skin.y - 1u)] * inWeights.z
           + J.joint[skin.x + min(inJoints.w, skin.y - 1u)] * inWeights.w;
    return m / w;
}

// People: joints that keep their girth.
Posed limb_vertex(Posed v, uvec3 skin) {
    float w = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (w <= 0.0001) return v;
    DualQuat sum = DualQuat(vec4(0.0), vec4(0.0));
    for (int i = 0; i < 4; ++i) mix_in(sum, J.joint[skin.x + min(inJoints[i], skin.y - 1u)], inWeights[i]);
    float len = length(sum.turn);
    sum.turn /= len;
    sum.shift /= len;
    return Posed(moved(sum, v.position), turned(sum, v.normal));
}

Posed posed_vertex(vec3 position, vec3 normal, uvec3 skin) {
    Posed v = Posed(position, normal);
    if (FACE) add_shapes(v, skin.z);
    if (skin.y == 0u) return v;
    if (LIVING) return limb_vertex(v, skin);
    mat4 bent = skin_matrix(skin);
    return Posed((bent * vec4(v.position, 1.0)).xyz, mat3(bent) * v.normal);
}

// The shaft of a capsule, along its own axis.
vec3 shaft(float half_height) {
    return FACE ? vec3(0.0) : vec3(0.0, inCap * half_height, 0.0);
}

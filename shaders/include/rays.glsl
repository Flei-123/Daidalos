// Rays through the scene's triangles, the ones outside the picture included. What finds
// them is one of two: the graphics card's own units (ray_query.glsl), or a tree of boxes
// over the instances and one per mesh, walked in the shader (ray_walk.glsl). Filled by
// src/rhi_vulkan_rays.cpp, whose structs these mirror.

layout(constant_id = 1) const bool RAYS = false;    // set per pipeline, see ScenePassBits

struct RayTriangle { vec3 a; uint corner; vec3 b; uint unused0; vec3 c; uint unused1; };
struct RayInstance {
    vec4  to_mesh[3];           // rows of the matrix from the world into the mesh
    vec3  color; float roughness;
    vec4  uv;                   // tiling (0 = the material's), offset
    uint  root, vertices, material, flags;
    float emissive;
    uint  light_map;
    uint  scene_root;           // only in the first one
    uint  first_triangle;
};
struct RayMaterial {
    vec4 base;                  // rgb, alpha cutoff
    vec4 emissive;              // rgb, layer of its picture or -1
    vec4 surface;               // metallic, roughness, layer of the colour picture or -1
    vec4 uv;                    // tiling, offset
    vec4 projection;            // from the world instead of by uv: on, 1 / metres per repeat
};
const uint RAY_CASTS_SHADOW = 1u, RAY_CHECKER = 2u, RAY_POSED = 4u;

layout(std430, set = 2, binding = 1) readonly buffer RayTriangles { RayTriangle items[]; } gRayTriangles;
layout(std430, set = 2, binding = 2) readonly buffer RayInstances { RayInstance items[]; } gRayInstances;
layout(std430, set = 2, binding = 3) readonly buffer RayMaterials { RayMaterial items[]; } gRayMaterials;
layout(std430, set = 2, binding = 4) readonly buffer RayVertices  { float items[]; } gRayVertices;
layout(std430, set = 2, binding = 5) readonly buffer RayIndices   { uint items[]; } gRayIndices;
layout(set = 2, binding = 6) uniform sampler2DArray uRayPictures;

// dai_vertex, counted in floats
const uint VERTEX_SIZE = 14u, VERTEX_NORMAL = 3u, VERTEX_UV = 7u, VERTEX_LIGHT_MAP_UV = 10u;

const uint  NOBODY = 0xFFFFFFFFu;
const float MISSED = 1e30;

// Also meet triangles from behind: the probes of the live grid must know when
// they sit inside something.
bool two_sided_rays = false;

struct RayHit {
    float dist;
    uint  instance, triangle;       // instance = NOBODY: nothing hit
    vec2  at;                       // shares of the second and third corner
};

// Triangle, instance and vertex data at a corner of the triangle.
uint ray_vertex(RayHit hit, uint corner) {
    return (gRayIndices.items[gRayTriangles.items[hit.triangle].corner + corner] +
            gRayInstances.items[hit.instance].vertices) * VERTEX_SIZE;
}

vec2 ray_vec2(uint at) { return vec2(gRayVertices.items[at], gRayVertices.items[at + 1u]); }
vec3 ray_vec3(uint at) { return vec3(ray_vec2(at), gRayVertices.items[at + 2u]); }

vec2 ray_mix(RayHit hit, vec2 a, vec2 b, vec2 c) { return a + (b - a) * hit.at.x + (c - a) * hit.at.y; }

// `flat_uv` are the mesh's own coordinates; the counterpart of shaders/mesh.vert
// and of tri_places() in surface_maps.glsl.
vec2 ray_picture_place(RayHit hit, vec2 flat_uv) {
    vec4 own = gRayInstances.items[hit.instance].uv;
    vec4 material = gRayMaterials.items[gRayInstances.items[hit.instance].material].uv;
    return flat_uv * (own.x != 0.0 || own.y != 0.0 ? own.xy : material.xy) + material.zw + own.zw;
}

// Leaves are cut out of their triangles by the picture's alpha.
bool ray_hole(RayHit hit) {
    RayMaterial m = gRayMaterials.items[gRayInstances.items[hit.instance].material];
    if (m.base.w <= 0.0 || m.surface.z < 0.0) return false;
    vec2 uv = ray_mix(hit, ray_vec2(ray_vertex(hit, 0u) + VERTEX_UV), ray_vec2(ray_vertex(hit, 1u) + VERTEX_UV),
                      ray_vec2(ray_vertex(hit, 2u) + VERTEX_UV));
    return textureLod(uRayPictures, vec3(ray_picture_place(hit, uv), m.surface.z), 0.0).a < m.base.w;
}

// RayHit walk_scene(vec3 from, vec3 dir, float reach, bool shadow): the nearest thing along
// the ray, or with `shadow` anything that stands in it. A shadow falls from both sides of a
// triangle, but only its front shows in a reflection, as it does to the camera.
#ifdef RAY_UNITS
#include "ray_query.glsl"
#else
#include "ray_walk.glsl"
#endif

// Where a ray leaves a surface: off it by more than rounding and the flat facets
// of a round thing amount to.
vec3 ray_start(vec3 world, vec3 N) {
    return world + N * (0.001 + 0.0005 * length(world - F.cam_pos.xyz));
}

bool ray_reaches(vec3 from, vec3 to) {
    return walk_scene(from, to - from, 0.999, true).instance == NOBODY;
}

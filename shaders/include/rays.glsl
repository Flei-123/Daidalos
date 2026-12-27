// Rays through the scene's triangles, the ones outside the picture included: a
// tree of boxes over the instances and one per mesh, walked in the shader. Filled
// by src/rhi_vulkan_rays.cpp, whose structs these mirror.

layout(constant_id = 1) const bool RAYS = false;    // set per pipeline, see ScenePassBits

struct RayNode     { vec3 lo; uint first; vec3 hi; uint count; };
struct RayTriangle { vec3 a; uint corner; vec3 ab; uint unused0; vec3 ac; uint unused1; };
struct RayInstance {
    vec4  to_mesh[3];           // rows of the matrix from the world into the mesh
    vec3  color; float roughness;
    vec4  uv;                   // tiling (0 = the material's), offset
    uint  root, vertices, material, flags;
    float emissive;
    uint  light_map;
    uint  scene_root, unused;   // scene_root only in the first one
};
struct RayMaterial {
    vec4 base;                  // rgb, alpha cutoff
    vec4 emissive;              // rgb, layer of its picture or -1
    vec4 surface;               // metallic, roughness, layer of the colour picture or -1
    vec4 uv;                    // tiling, offset
    vec4 projection;            // from the world instead of by uv: on, 1 / metres per repeat
};
const uint RAY_CASTS_SHADOW = 1u, RAY_CHECKER = 2u, RAY_POSED = 4u;

layout(std430, set = 2, binding = 0) readonly buffer RayNodes     { RayNode items[]; } gRayNodes;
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
const int   STACK = 64;             // two trees of at most DEEPEST levels each
const int   MOST_STEPS = 2048;      // a broken tree must not hang the graphics card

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

float box_entry(RayNode n, vec3 from, vec3 inverse_dir, float reach) {
    vec3 a = (n.lo - from) * inverse_dir, b = (n.hi - from) * inverse_dir;
    vec3 enter = min(a, b), leave = max(a, b);
    float first = max(max(enter.x, enter.y), max(enter.z, 0.0));
    float last = min(min(leave.x, leave.y), min(leave.z, reach));
    return first <= last * 1.000001 ? first : MISSED;       // rounding must not open gaps between boxes
}

vec3 inverse_direction(vec3 dir) {
    return 1.0 / mix(dir, vec3(1e-12), lessThan(abs(dir), vec3(1e-12)));
}

// Leaves are cut out of their triangles by the picture's alpha.
bool ray_hole(RayHit hit) {
    RayMaterial m = gRayMaterials.items[gRayInstances.items[hit.instance].material];
    if (m.base.w <= 0.0 || m.surface.z < 0.0) return false;
    vec2 uv = ray_mix(hit, ray_vec2(ray_vertex(hit, 0u) + VERTEX_UV), ray_vec2(ray_vertex(hit, 1u) + VERTEX_UV),
                      ray_vec2(ray_vertex(hit, 2u) + VERTEX_UV));
    return textureLod(uRayPictures, vec3(ray_picture_place(hit, uv), m.surface.z), 0.0).a < m.base.w;
}

// Moeller and Trumbore. A shadow falls from both sides of a triangle, but only
// its front shows in a reflection, as it does to the camera.
void ray_triangle(uint index, uint instance, vec3 from, vec3 dir, bool shadow, inout RayHit hit) {
    RayTriangle t = gRayTriangles.items[index];
    vec3 p = cross(dir, t.ac);
    float det = dot(t.ab, p);
    if (shadow || two_sided_rays ? det == 0.0 : det <= 0.0) return;
    float scale = 1.0 / det;
    vec3 s = from - t.a;
    float u = dot(s, p) * scale;
    vec3 q = cross(s, t.ab);
    float v = dot(dir, q) * scale, dist = dot(t.ac, q) * scale;
    if (u < 0.0 || v < 0.0 || u + v > 1.0 || dist <= 0.0 || dist >= hit.dist) return;
    RayHit nearer = RayHit(dist, instance, index, vec2(u, v));
    if (!ray_hole(nearer)) hit = nearer;
}

// The nearest thing along the ray, or with `shadow` anything that stands in it.
RayHit walk_scene(vec3 from, vec3 dir, float reach, bool shadow) {
    RayHit hit = RayHit(reach, NOBODY, 0u, vec2(0.0));
    vec3 o = from, d = dir, inverse_dir = inverse_direction(dir);
    uint instance = NOBODY;
    uint node_of[STACK];
    float entry_of[STACK];
    int top = 0, below_mesh = 0;        // height of the stack when the mesh was entered
    uint at = gRayInstances.items[0].scene_root;
    bool inside = box_entry(gRayNodes.items[at], o, inverse_dir, reach) < MISSED;
    for (int i = 0; i < MOST_STEPS; ++i) {
        if (!inside) {
            if (instance != NOBODY && top == below_mesh) {
                instance = NOBODY;
                o = from; d = dir; inverse_dir = inverse_direction(dir);
            }
            if (top == 0) break;
            --top;
            at = node_of[top];
            if (entry_of[top] >= hit.dist) continue;
        }
        inside = false;
        RayNode n = gRayNodes.items[at];
        if (n.count > 0u && instance != NOBODY) {
            for (uint k = 0u; k < n.count; ++k) ray_triangle(n.first + k, instance, o, d, shadow, hit);
            if (shadow && hit.instance != NOBODY) break;
        } else if (n.count > 0u) {
            RayInstance in_ = gRayInstances.items[n.first];
            if (shadow && (in_.flags & RAY_CASTS_SHADOW) == 0u) continue;
            instance = n.first;
            below_mesh = top;
            // not normalised: distances along the ray stay metres in the world
            o = vec3(dot(in_.to_mesh[0], vec4(from, 1.0)), dot(in_.to_mesh[1], vec4(from, 1.0)),
                     dot(in_.to_mesh[2], vec4(from, 1.0)));
            d = vec3(dot(in_.to_mesh[0].xyz, dir), dot(in_.to_mesh[1].xyz, dir), dot(in_.to_mesh[2].xyz, dir));
            inverse_dir = inverse_direction(d);
            at = in_.root;
            inside = box_entry(gRayNodes.items[at], o, inverse_dir, hit.dist) < MISSED;
        } else {
            float left = box_entry(gRayNodes.items[n.first], o, inverse_dir, hit.dist);
            float right = box_entry(gRayNodes.items[n.first + 1u], o, inverse_dir, hit.dist);
            bool left_first = left <= right;
            float near = left_first ? left : right, far = left_first ? right : left;
            if (near >= MISSED) continue;
            if (far < MISSED) {
                node_of[top] = left_first ? n.first + 1u : n.first;
                entry_of[top] = far;
                ++top;
            }
            at = left_first ? n.first : n.first + 1u;
            inside = true;
        }
    }
    return hit;
}

// Where a ray leaves a surface: off it by more than rounding and the flat facets
// of a round thing amount to.
vec3 ray_start(vec3 world, vec3 N) {
    return world + N * (0.001 + 0.0005 * length(world - F.cam_pos.xyz));
}

bool ray_reaches(vec3 from, vec3 to) {
    return walk_scene(from, to - from, 0.999, true).instance == NOBODY;
}

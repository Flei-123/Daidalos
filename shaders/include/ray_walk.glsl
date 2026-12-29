// Finds what a ray meets by walking trees of boxes, on every graphics card.

struct RayNode { vec3 lo; uint first; vec3 hi; uint count; };

layout(std430, set = 2, binding = 0) readonly buffer RayNodes { RayNode items[]; } gRayNodes;

const int STACK = 64;               // two trees of at most DEEPEST levels each
const int MOST_STEPS = 2048;        // a broken tree must not hang the graphics card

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

// Moeller and Trumbore.
void ray_triangle(uint index, uint instance, vec3 from, vec3 dir, bool shadow, inout RayHit hit) {
    RayTriangle t = gRayTriangles.items[index];
    vec3 ab = t.b - t.a, ac = t.c - t.a, p = cross(dir, ac);
    float det = dot(ab, p);
    if (shadow || two_sided_rays ? det == 0.0 : det <= 0.0) return;
    float scale = 1.0 / det;
    vec3 s = from - t.a;
    float u = dot(s, p) * scale;
    vec3 q = cross(s, ab);
    float v = dot(dir, q) * scale, dist = dot(ac, q) * scale;
    if (u < 0.0 || v < 0.0 || u + v > 1.0 || dist <= 0.0 || dist >= hit.dist) return;
    RayHit nearer = RayHit(dist, instance, index, vec2(u, v));
    if (!ray_hole(nearer)) hit = nearer;
}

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

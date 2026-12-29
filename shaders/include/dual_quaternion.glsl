// Joints as rotation and shift that are mixed without shrinking: a wrist mixed out of
// matrices gets thin like a wrung cloth (L. Kavan et al., "Skinning with Dual
// Quaternions"). Only for joints that turn and move but never scale.
// src/rhi_vulkan_ray_meshes.cpp does the same on the processor.

struct DualQuat { vec4 turn, shift; };

vec4 quat_times(vec4 a, vec4 b) {
    return vec4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz));
}

// The largest of the four parts comes first out of the root, so none is lost in rounding.
vec4 quat_of(mat4 m) {
    vec4 q = m[0][0] + m[1][1] + m[2][2] > 0.0
        ? vec4(m[1][2] - m[2][1], m[2][0] - m[0][2], m[0][1] - m[1][0], 1.0 + m[0][0] + m[1][1] + m[2][2])
        : m[0][0] > m[1][1] && m[0][0] > m[2][2]
        ? vec4(1.0 + m[0][0] - m[1][1] - m[2][2], m[0][1] + m[1][0], m[2][0] + m[0][2], m[1][2] - m[2][1])
        : m[1][1] > m[2][2]
        ? vec4(m[0][1] + m[1][0], 1.0 + m[1][1] - m[0][0] - m[2][2], m[1][2] + m[2][1], m[2][0] - m[0][2])
        : vec4(m[2][0] + m[0][2], m[1][2] + m[2][1], 1.0 + m[2][2] - m[0][0] - m[1][1], m[0][1] - m[1][0]);
    return normalize(q);
}

DualQuat dual_of(mat4 m) {
    vec4 q = quat_of(m);
    return DualQuat(q, 0.5 * quat_times(vec4(m[3].xyz, 0.0), q));
}

void mix_in(inout DualQuat sum, mat4 m, float weight) {
    if (weight <= 0.0) return;
    DualQuat d = dual_of(m);
    if (dot(sum.turn, d.turn) < 0.0) weight = -weight;      // the short way round
    sum.turn += weight * d.turn;
    sum.shift += weight * d.shift;
}

vec3 turned(DualQuat d, vec3 v) { return v + 2.0 * cross(d.turn.xyz, cross(d.turn.xyz, v) + d.turn.w * v); }

vec3 moved(DualQuat d, vec3 v) {
    return turned(d, v) + 2.0 * (d.turn.w * d.shift.xyz - d.shift.w * d.turn.xyz + cross(d.turn.xyz, d.shift.xyz));
}

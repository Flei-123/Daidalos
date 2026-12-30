// Column major 4x4 matrices for the Vulkan clip space (y down, depth 0..1).

#include "rhi_vulkan.hpp"

Mat4 mat_identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f; return r; }

Mat4 mat_mul(const Mat4 &a, const Mat4 &b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 4; ++i) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[k * 4 + i] * b.m[c * 4 + k];
            r.m[c * 4 + i] = s;
        }
    return r;
}

static void v_sub(const float a[3], const float b[3], float o[3]) { o[0]=a[0]-b[0]; o[1]=a[1]-b[1]; o[2]=a[2]-b[2]; }
void v_cross(const float a[3], const float b[3], float o[3]) {
    o[0]=a[1]*b[2]-a[2]*b[1]; o[1]=a[2]*b[0]-a[0]*b[2]; o[2]=a[0]*b[1]-a[1]*b[0];
}
float v_dot(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
void v_norm(float a[3]) { float l = sqrtf(v_dot(a,a)); if (l > 1e-8f) { a[0]/=l; a[1]/=l; a[2]/=l; } }

Mat4 mat_look_at(const float eye[3], const float ctr[3], const float up[3]) {
    float f[3], s[3], u[3];
    v_sub(ctr, eye, f); v_norm(f);
    v_cross(f, up, s);  v_norm(s);
    v_cross(s, f, u);
    Mat4 r = mat_identity();
    r.m[0]=s[0]; r.m[4]=s[1]; r.m[8]=s[2];
    r.m[1]=u[0]; r.m[5]=u[1]; r.m[9]=u[2];
    r.m[2]=-f[0]; r.m[6]=-f[1]; r.m[10]=-f[2];
    r.m[12]=-v_dot(s, eye); r.m[13]=-v_dot(u, eye); r.m[14]=v_dot(f, eye);
    return r;
}

Mat4 mat_perspective(float fov_deg, float aspect, float zn, float zf) {
    float t = tanf(fov_deg * 3.14159265f / 360.0f);
    Mat4 r{};
    r.m[0]  = 1.0f / (aspect * t);
    r.m[5]  = -1.0f / t;                 // y down in Vulkan clip space
    r.m[10] = zn / (zf - zn);            // reversed depth, rhi_vulkan_depth.hpp
    r.m[11] = -1.0f;
    r.m[14] = (zn * zf) / (zf - zn);
    return r;
}

Mat4 mat_ortho(float l, float rr, float b, float t, float zn, float zf) {
    Mat4 r = mat_identity();
    r.m[0]  = 2.0f / (rr - l);
    r.m[5]  = -2.0f / (t - b);           // same y flip as the perspective matrix
    r.m[10] = 1.0f / (zf - zn);          // reversed depth, rhi_vulkan_depth.hpp
    r.m[12] = -(rr + l) / (rr - l);
    r.m[13] = (t + b) / (t - b);
    r.m[14] = zf / (zf - zn);
    return r;
}

// Six planes straight out of the view projection (Gribb/Hartmann): the four sides,
// then near (z <= w) and far (z >= 0), which is what reversed depth makes of them.
Frustum::Frustum(const Mat4 &vp) {
    for (int p = 0; p < 6; ++p) {
        const int axis = p / 2;
        const float sign = (p & 1) ? -1.0f : 1.0f;
        const float of_w = p == FAR_PLANE ? 0.0f : 1.0f;
        const float of_axis = p == NEAR_PLANE ? -1.0f : (p == FAR_PLANE ? 1.0f : sign);
        for (int c = 0; c < 4; ++c) planes[p][c] = of_w * vp.m[c * 4 + 3] + of_axis * vp.m[c * 4 + axis];
        float len = sqrtf(planes[p][0] * planes[p][0] + planes[p][1] * planes[p][1] +
                          planes[p][2] * planes[p][2]);
        if (len > 1e-8f) for (int c = 0; c < 4; ++c) planes[p][c] /= len;
    }
}

bool Frustum::holds_sphere(const dai_vec3 &at, float radius) const {
    for (const auto &p : planes)
        if (p[0] * at.x + p[1] * at.y + p[2] * at.z + p[3] < -radius) return false;
    return true;
}

bool Frustum::holds_caster(const dai_vec3 &at, float radius) const {
    for (int i = 0; i < 6; ++i) {
        const float *p = planes[i];
        if (i != NEAR_PLANE && p[0] * at.x + p[1] * at.y + p[2] * at.z + p[3] < -radius) return false;
    }
    return true;
}

bool Frustum::shaded_by(const dai_vec3 &at, float radius, const float sun[3]) const {
    for (const auto &p : planes) {
        const bool leads_inside = p[0] * sun[0] + p[1] * sun[1] + p[2] * sun[2] < 0;
        if (!leads_inside && p[0] * at.x + p[1] * at.y + p[2] * at.z + p[3] < -radius) return false;
    }
    return true;
}

bool mat_invert(const Mat4 &in, Mat4 *out) {
    const float *m = in.m; float inv[16];
    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];
    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11] - m[4]*m[3]*m[9]  - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10] + m[4]*m[2]*m[9]  + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];
    float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (fabsf(det) < 1e-20f) return false;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) out->m[i] = inv[i] * det;
    return true;
}

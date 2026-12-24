#version 450
// One face of one level of a reflection probe: the picture as a surface of that
// roughness blurs it. GGX samples around the direction, each read from the
// level whose texels are as wide as the gap between samples (B. Karis, "Real
// Shading in Unreal Engine 4").

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform samplerCube uPicture;
layout(push_constant) uniform Push { int face; float roughness; } P;

const float PI = 3.14159265;
const uint SAMPLES = 64u;

vec3 face_direction(vec2 uv) {
    vec2 at = uv * 2.0 - 1.0;
    if (P.face == 0) return vec3(1.0, -at.y, -at.x);
    if (P.face == 1) return vec3(-1.0, -at.y, at.x);
    if (P.face == 2) return vec3(at.x, 1.0, at.y);
    if (P.face == 3) return vec3(at.x, -1.0, -at.y);
    if (P.face == 4) return vec3(at.x, -at.y, 1.0);
    return vec3(-at.x, -at.y, -1.0);
}

vec2 hammersley(uint i) {
    return vec2((float(i) + 0.5) / float(SAMPLES), float(bitfieldReverse(i)) * 2.3283064365386963e-10);
}

void main() {
    vec3 N = normalize(face_direction(vUV));
    if (P.roughness <= 0.0) { outColor = vec4(textureLod(uPicture, N, 0.0).rgb, 1.0); return; }
    vec3 side = normalize(cross(abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N));
    vec3 up = cross(N, side);
    float a2 = pow(P.roughness, 4.0);
    float size = float(textureSize(uPicture, 0).x);
    float texel_angle = 4.0 * PI / (6.0 * size * size);

    vec4 sum = vec4(0.0);
    for (uint i = 0u; i < SAMPLES; ++i) {
        vec2 u = hammersley(i);
        float cos_h = sqrt((1.0 - u.y) / (1.0 + (a2 - 1.0) * u.y));
        float sin_h = sqrt(1.0 - cos_h * cos_h);
        vec3 H = side * (cos(2.0 * PI * u.x) * sin_h) + up * (sin(2.0 * PI * u.x) * sin_h) + N * cos_h;
        vec3 L = reflect(-N, H);
        float facing = dot(N, L);
        if (facing <= 0.0) continue;
        float d = cos_h * cos_h * (a2 - 1.0) + 1.0;
        float density = a2 / (PI * d * d) * 0.25;      // seen from straight above
        float level = 0.5 * log2(1.0 / (float(SAMPLES) * density * texel_angle)) + 1.0;
        sum += vec4(textureLod(uPicture, L, max(level, 0.0)).rgb, 1.0) * facing;
    }
    outColor = vec4(sum.rgb / sum.a, 1.0);
}

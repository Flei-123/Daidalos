#version 450
#extension GL_GOOGLE_include_directive : require
// Daidalos surface shader: glTF 2.0 metallic-roughness, one model for
// everything. Four maps (base colour, ORM, normal, emissive), Cook-Torrance
// GGX specular, hemisphere ambient, shadow map, fog. Output is linear HDR.
//
// No node graph on purpose. A material is DATA - which is what makes the
// Blender -> engine round trip boring instead of a baking session.

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec2 vMat;            // instance roughness, instance emissive
layout(location = 4) flat in uint vFlags;
layout(location = 5) in vec2 vUV;

#include "include/frame.glsl"
#include "include/lighting.glsl"

layout(set = 1, binding = 0) uniform sampler2D uBaseColor;
layout(set = 1, binding = 1) uniform sampler2D uORM;        // occlusion / roughness / metallic
layout(set = 1, binding = 2) uniform sampler2D uNormal;
layout(set = 1, binding = 3) uniform sampler2D uEmissive;

layout(push_constant) uniform Mat {
    vec4 base_color;   // rgb, w = alpha cutoff
    vec4 emissive;     // rgb, w = flags
    vec4 scalars;      // metallic, roughness, normal strength, mirror
    vec4 extra;        // occlusion strength, has_maps, has_normal_map, shadow view
    vec4 uv;           // tiling xy, offset zw - applied in the vertex stage
    vec4 tri;          // triplanar: on, 1/metres per repeat, blend sharpness
} M;

layout(location = 0) out vec4 outColor;
#include "include/surface_target.glsl"

const uint FLAG_CHECKER = 2u;
// Only x and y are stored: block compression gives them all its precision, and
// a direction out of the surface has just one z that fits.
vec3 stored_normal(vec2 uv) {
    vec2 xy = texture(uNormal, uv).xy * 2.0 - 1.0;
    return vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
}

// Tangent frame from screen space derivatives. Saves a vertex attribute and,
// more importantly, saves every asset from needing baked tangents that must
// match the engine's convention exactly. (Schueler, ShaderX5.)
//
// With y down on screen T and B come out as the NEGATIVE gradients of u and v.
// Red leans along +u, so T is turned around; maps are +Y up (glTF), so green
// leans against v and B is right as it is.
vec3 apply_normal_map(vec3 N, vec3 world, vec2 uv, float strength) {
    vec3 dp1 = dFdx(world), dp2 = dFdy(world);
    vec2 duv1 = dFdx(uv),   duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float inv = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
    vec3 n = stored_normal(uv);
    n.xy *= strength;
    return normalize(mat3(-T * inv, B * inv, N) * n);
}

// ---- world projection (triplanar) ---------------------------------------
//
// A wall built out of boxes and CSG cuts has no UV set worth sampling: the
// hole a door leaves behind is new geometry with no unwrap, and a box scaled
// to 4 m does not stretch its texture the way a 1 m box does. So the maps are
// projected along the three world axes instead and blended by the surface
// normal. Three samples per map, which is why the material has to ask for it.
//
// The projection is in METRES: M.tri.y is 1/(metres per repeat), so a 2 m
// tiling is 2 m on every wall in the scene regardless of how the wall was
// built, and two walls meeting in a corner continue each other's pattern.
//
// The per axis UVs are flipped by the sign of the normal so that the texture
// is not mirrored on the back side of an object, and the same sign is applied
// to the tangent normal's x below - the two have to agree or the normal map
// points the wrong way on exactly half of the geometry.
vec3 tri_weights(vec3 n) {
    vec3 w = pow(abs(n), vec3(M.tri.z));
    return w / max(w.x + w.y + w.z, 1e-6);
}
vec2 tri_uv_x(vec3 p, vec3 sg) { return (vec2(p.z * -sg.x, p.y)) * M.tri.y + M.uv.zw; }
vec2 tri_uv_y(vec3 p, vec3 sg) { return (vec2(p.x * sg.y, p.z * -sg.y)) * M.tri.y + M.uv.zw; }
vec2 tri_uv_z(vec3 p, vec3 sg) { return (vec2(p.x * sg.z, p.y)) * M.tri.y + M.uv.zw; }

vec4 tri_sample(sampler2D t, vec3 p, vec3 sg, vec3 w) {
    return texture(t, tri_uv_x(p, sg)) * w.x
         + texture(t, tri_uv_y(p, sg)) * w.y
         + texture(t, tri_uv_z(p, sg)) * w.z;
}

// Normal maps cannot be blended like colours: each of the three samples is a
// tangent space normal in a DIFFERENT frame, and averaging them straightens
// out every detail. Reoriented per axis first (the whiteout blend), then
// blended - which is the one part of triplanar that is not simply "sample
// three times".
vec3 tri_normal(vec3 N, vec3 p, vec3 sg, vec3 w, float strength) {
    vec3 nx = stored_normal(tri_uv_x(p, sg));
    vec3 ny = stored_normal(tri_uv_y(p, sg));
    vec3 nz = stored_normal(tri_uv_z(p, sg));
    nx.xy *= strength; ny.xy *= strength; nz.xy *= strength;
    // undo the uv flip, so the detail leans the same way on both sides; green
    // leans against v here as well
    nx.x *= -sg.x; ny.x *= sg.y; nz.x *= sg.z;
    nx.y = -nx.y;  ny.y *= sg.y; nz.y = -nz.y;
    // whiteout blend: keep the surface normal's own tilt, add the map's
    nx = vec3(nx.xy + N.zy, abs(nx.z) * N.x);
    ny = vec3(ny.xy + N.xz, abs(ny.z) * N.y);
    nz = vec3(nz.xy + N.xy, abs(nz.z) * N.z);
    return normalize(nx.zyx * w.x + ny.xzy * w.y + nz.xyz * w.z);
}

void main() {
    vec2 uv = vUV;
    // The geometric normal decides the blend, so it is needed before the
    // normal map is applied - the map must not steer its own projection.
    vec3 gN = normalize(vNormal);
    bool tri = M.tri.x > 0.5;
    vec3 tri_sign = vec3(gN.x < 0.0 ? -1.0 : 1.0, gN.y < 0.0 ? -1.0 : 1.0,
                         gN.z < 0.0 ? -1.0 : 1.0);
    vec3 tri_w = tri ? tri_weights(gN) : vec3(0.0);

    vec4 base = M.base_color;
    base.rgb *= vColor;
    if (M.extra.y > 0.5)
        base *= tri ? tri_sample(uBaseColor, vWorld, tri_sign, tri_w)
                    : texture(uBaseColor, uv);
    if (M.base_color.w > 0.0 && base.a < M.base_color.w) discard;

    if ((vFlags & FLAG_CHECKER) != 0u) {
        vec2  c = vWorld.xz * 0.25;
        float f = max(fwidth(c.x), fwidth(c.y));
        float k = mod(floor(c.x) + floor(c.y), 2.0);
        base.rgb *= mix(mix(0.68, 1.0, k), 0.84, clamp(f * 2.2, 0.0, 1.0));
    }

    float metallic  = M.scalars.x;
    float roughness = M.scalars.y * clamp(vMat.x, 0.02, 4.0);
    float occlusion = 1.0;
    if (M.extra.y > 0.5) {
        vec3 orm = tri ? tri_sample(uORM, vWorld, tri_sign, tri_w).rgb
                       : texture(uORM, uv).rgb;
        occlusion = mix(1.0, orm.r, M.extra.x);
        roughness *= orm.g;
        metallic  *= orm.b;
    }
    roughness = clamp(roughness, 0.045, 1.0);
    metallic  = clamp(metallic, 0.0, 1.0);

    vec3 N = gN;
    if (M.extra.z > 0.5)
        N = tri ? tri_normal(gN, vWorld, tri_sign, tri_w, M.scalars.z)
                : apply_normal_map(N, vWorld, uv, M.scalars.z);
    Surface s;
    s.world = vWorld;
    s.normal = N;
    s.albedo = base.rgb;
    s.metallic = metallic;
    s.roughness = roughness;
    s.occlusion = occlusion;
    s.mirror = M.scalars.w;
    write_surface(s);
    float sh;
    vec3 color = light_surface(s, sh);

    vec3 emissive = M.emissive.rgb;
    if (M.extra.y > 0.5)
        emissive *= tri ? tri_sample(uEmissive, vWorld, tri_sign, tri_w).rgb
                        : texture(uEmissive, uv).rgb;
    color += emissive;
    color = mix(color, base.rgb, clamp(vMat.y, 0.0, 1.0));      // per instance emissive tint

    color = apply_fog(color, vWorld);

    // DAI_DEBUG_SHADOW=1 paints the raw shadow term: white = lit, black =
    // occluded. A uniformly white frame means the shadow map never got written.
    if (F.cam_pos.w > 1.5) { outColor = vec4(vec3(sh), 1.0); return; }

    outColor = vec4(color, 1.0);
}

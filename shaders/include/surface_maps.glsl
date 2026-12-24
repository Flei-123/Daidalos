// Reading a material's maps: through the mesh's UV set or projected along the
// three world axes, with an optional detail map and a break in the repeat.
// Needs the samplers uBaseColor .. uDetail and the push constants M.

// Set per pipeline from the material, see ScenePassBits.
layout(constant_id = 7) const bool MAPS = false;
layout(constant_id = 8) const bool TRIPLANAR = false;
layout(constant_id = 9) const bool ANTI_TILING = false;

// ---- one place on the maps ----------------------------------------------
//
// With anti-tiling every place is read twice, each time shifted by an offset
// that changes from patch to patch, and the two are blended where the patches
// meet. No two repeats look alike then. The maps themselves are only shifted,
// never turned, so a normal still leans the way it was baked. (After Inigo
// Quilez, "texture repetition".)
struct MapPlace {
    vec2  a, b;       // the same place in two patches; b only counts when mixing
    vec2  dx, dy;     // slope of the unshifted uv: the offsets jump between
                      // patches, and the hardware would read the jump as distance
    float mixing;     // 0 = only a
    vec3  detail;     // lean x, y and brightness of the detail map; 0, 0, 1 = none
};

const float PATCHES_PER_REPEAT = 0.8;
const float PATCH_LEVELS = 8.0;

float patch_hash(vec2 cell) {
    vec3 p = fract(vec3(cell.xyx) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float patch_noise(vec2 p) {
    vec2 cell = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(patch_hash(cell), patch_hash(cell + vec2(1, 0)), f.x),
               mix(patch_hash(cell + vec2(0, 1)), patch_hash(cell + vec2(1, 1)), f.x), f.y);
}

vec2 patch_offset(float level) { return fract(sin(vec2(3.0, 7.0) * level) * 43.7); }

MapPlace map_place(vec2 uv, vec2 dx, vec2 dy) {
    MapPlace m;
    m.a = m.b = uv;
    m.dx = dx;
    m.dy = dy;
    m.mixing = 0.0;
    if (ANTI_TILING) {
        float level = patch_noise(uv * PATCHES_PER_REPEAT) * PATCH_LEVELS;
        m.a = uv + patch_offset(floor(level));
        m.b = uv + patch_offset(floor(level) + 1.0);
        m.mixing = smoothstep(0.3, 0.7, fract(level));
    }
    m.detail = vec3(0.0, 0.0, 1.0);
    if (M.detail.y > 0.0) {
        // Its mips average to no lean and brightness 1: it fades by itself.
        vec3 d = textureGrad(uDetail, uv * M.detail.x, dx * M.detail.x, dy * M.detail.x).rgb * 2.0 - 1.0;
        m.detail = vec3(d.xy, 1.0 + d.z) * M.detail.y + vec3(0.0, 0.0, 1.0 - M.detail.y);
    }
    return m;
}

MapPlace map_place(vec2 uv) { return map_place(uv, dFdx(uv), dFdy(uv)); }

// For places the hardware cannot work out the slope of.
vec4 read_place(sampler2D t, MapPlace m) {
    vec4 a = textureGrad(t, m.a, m.dx, m.dy);
    return ANTI_TILING && m.mixing > 0.0 ? mix(a, textureGrad(t, m.b, m.dx, m.dy), m.mixing) : a;
}

vec4 read_map(sampler2D t, MapPlace m) { return ANTI_TILING ? read_place(t, m) : texture(t, m.a); }

// Only x and y are stored: block compression gives them all its precision, and
// a direction out of the surface has just one z that fits.
vec3 read_normal(vec2 texel, MapPlace m) {
    // Without a normal map the slot holds the white default, which leans.
    vec2 xy = M.extra.z > 0.5 ? texel * 2.0 - 1.0 : vec2(0.0);
    return vec3(xy * M.scalars.z + m.detail.xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
}

// ---- through the UV set --------------------------------------------------
//
// Tangent frame from screen space derivatives. Saves a vertex attribute and,
// more importantly, saves every asset from needing baked tangents that must
// match the engine's convention exactly. (Schueler, ShaderX5.)
//
// With y down on screen T and B come out as the NEGATIVE gradients of u and v.
// Red leans along +u, so T is turned around; maps are +Y up (glTF), so green
// leans against v and B is right as it is.
vec3 uv_normal(vec3 N, vec3 world, MapPlace m) {
    vec3 dp1 = dFdx(world), dp2 = dFdy(world);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * m.dx.x + dp1perp * m.dy.x;
    vec3 B = dp2perp * m.dx.y + dp1perp * m.dy.y;
    float inv = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
    return normalize(mat3(-T * inv, B * inv, N) * read_normal(read_map(uNormal, m).xy, m));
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
// Nearly every surface faces one axis, so a projection that adds nothing to the
// picture is not read. That is a branch per pixel, in which the hardware cannot
// tell how fast the uv changes: the slopes are taken before it.
//
// A picture's top row is v = 0, so v runs down the walls and towards +z on the
// floor: a sign reads upright and unmirrored from every side. u turns around
// with the sign of the normal, and the normal's x with it.
struct TriPlaces {
    MapPlace x, y, z; // only filled where the weight is not zero
    vec3 weight;
    vec3 side;        // the sign of the surface normal, per axis
};

const float LEAST_SHARE = 1.0 / 512.0;      // less than one step of an 8 bit picture

TriPlaces tri_places(vec3 N, vec3 p) {
    TriPlaces t;
    t.side = vec3(N.x < 0.0 ? -1.0 : 1.0, N.y < 0.0 ? -1.0 : 1.0, N.z < 0.0 ? -1.0 : 1.0);
    t.weight = pow(abs(N), vec3(M.tri.z));
    t.weight /= max(t.weight.x + t.weight.y + t.weight.z, 1e-6);
    t.weight = max(t.weight - LEAST_SHARE, 0.0);
    t.weight /= t.weight.x + t.weight.y + t.weight.z;
    vec3 dx = dFdx(p) * M.tri.y, dy = dFdy(p) * M.tri.y;
    vec2 turn = vec2(-t.side.x, -1.0);
    if (t.weight.x > 0.0) t.x = map_place(p.zy * turn * M.tri.y + M.uv.zw, dx.zy * turn, dy.zy * turn);
    turn = vec2(t.side.y, 1.0);
    if (t.weight.y > 0.0) t.y = map_place(p.xz * turn * M.tri.y + M.uv.zw, dx.xz * turn, dy.xz * turn);
    turn = vec2(t.side.z, -1.0);
    if (t.weight.z > 0.0) t.z = map_place(p.xy * turn * M.tri.y + M.uv.zw, dx.xy * turn, dy.xy * turn);
    return t;
}

vec4 read_map(sampler2D map, TriPlaces t) {
    vec4 sum = vec4(0.0);
    if (t.weight.x > 0.0) sum += read_place(map, t.x) * t.weight.x;
    if (t.weight.y > 0.0) sum += read_place(map, t.y) * t.weight.y;
    if (t.weight.z > 0.0) sum += read_place(map, t.z) * t.weight.z;
    return sum;
}

float detail_brightness(TriPlaces t) {
    float sum = 0.0;
    if (t.weight.x > 0.0) sum += t.x.detail.z * t.weight.x;
    if (t.weight.y > 0.0) sum += t.y.detail.z * t.weight.y;
    if (t.weight.z > 0.0) sum += t.z.detail.z * t.weight.z;
    return sum;
}

// Normal maps cannot be blended like colours: each of the three samples is a
// tangent space normal in a DIFFERENT frame, and averaging them straightens
// out every detail. Reoriented per axis first (the whiteout blend), then
// blended - which is the one part of triplanar that is not simply "sample
// three times".
vec3 tri_normal(vec3 N, TriPlaces t) {
    vec3 sum = vec3(0.0);
    // into world directions: x follows u, green leans against v
    // whiteout blend: keep the surface normal's own tilt, add the map's
    if (t.weight.x > 0.0) {
        vec3 n = read_normal(read_place(uNormal, t.x).xy, t.x) * vec3(-t.side.x, 1.0, 1.0);
        sum += vec3(n.xy + N.zy, abs(n.z) * N.x).zyx * t.weight.x;
    }
    if (t.weight.y > 0.0) {
        vec3 n = read_normal(read_place(uNormal, t.y).xy, t.y) * vec3(t.side.y, -1.0, 1.0);
        sum += vec3(n.xy + N.xz, abs(n.z) * N.y).xzy * t.weight.y;
    }
    if (t.weight.z > 0.0) {
        vec3 n = read_normal(read_place(uNormal, t.z).xy, t.z) * vec3(t.side.z, 1.0, 1.0);
        sum += vec3(n.xy + N.xy, abs(n.z) * N.z) * t.weight.z;
    }
    return normalize(sum);
}

// Where the few rays of a pixel go: another place in every picture, so that many
// pictures averaged with each other (include/history.glsl, docs/FILM.md) see all of
// a rough reflection or a soft shadow.

float ray_number = F.quality.w * F.rays.w;      // of all the rays this pixel sends: one picture's follow another's

// Numbers without any order from one pixel to the next (M. Jarzynski and M. Olano,
// "Hash Functions for GPU Rendering", pcg3d). interleaved_noise() would not do: two
// of them make a grid, and what is left of the grain looks like woven cloth.
vec2 pixel_hash(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x;
    return vec2(v.xy >> 8u) / 16777216.0;       // 24 bits: all a float holds below 1
}

// Two even random numbers per pixel and ray; `use` keeps rays of one pixel
// that serve different ends apart. (M. Roberts, "The Unreasonable Effectiveness
// of Quasirandom Sequences".)
vec2 ray_random(int use) {
    return fract(pixel_hash(uvec3(gl_FragCoord.xy, use)) + ray_number * vec2(0.7548776662, 0.5698402910));
}

// Some frames of a gathered picture send a faint ray for all of them (J. Arvo and D. Kirk,
// "Particle Transport and Image Synthesis"): `senders` of `frames`, evenly spread and as many
// for every pixel. The ones that are sent count on without the gaps, or their even random
// numbers would be a few of a pattern.
bool sends_for_all(float senders, float frames, int use) {
    float turn = (ray_number + floor(pixel_hash(uvec3(gl_FragCoord.xy, use)).x * frames)) * senders;
    ray_number = floor(turn / frames);
    return mod(turn, frames) < senders;
}

// A mirrored direction off one of the facets a surface of that roughness shows
// towards V (J. Dupuy and A. Benyoub, "Sampling Visible GGX Normals with
// Spherical Caps").
vec3 glossy_direction(vec3 N, vec3 V, float roughness, vec2 u) {
    float a = roughness * roughness;
    vec3 side = normalize(abs(N.y) < 0.9 ? cross(vec3(0.0, 1.0, 0.0), N) : cross(vec3(1.0, 0.0, 0.0), N));
    mat3 frame = mat3(side, cross(N, side), N);
    vec3 view = V * frame;
    vec3 stretched = normalize(vec3(a * view.xy, max(view.z, 1e-4)));
    float turn = 6.2831853 * u.x, z = (1.0 - u.y) * (1.0 + stretched.z) - stretched.z;
    vec3 facet = vec3(sqrt(clamp(1.0 - z * z, 0.0, 1.0)) * vec2(cos(turn), sin(turn)), z) + stretched;
    facet = normalize(vec3(a * facet.xy, max(facet.z, 1e-6)));
    vec3 dir = reflect(-view, facet);
    dir.z = max(abs(dir.z), 1e-3);      // what would go into the surface bounces off it once more
    return normalize(frame * dir);
}

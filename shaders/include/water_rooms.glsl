// Boxes that keep the open water out, dry or with their own water
// (dai_water_room). The including block has room_count and room_lo/room_hi.

const int WATER_ROOMS = 16;         // DAI_WATER_ROOMS

bool in_box(vec3 p, vec3 lo, vec3 hi) { return all(greaterThanEqual(p, lo)) && all(lessThanEqual(p, hi)); }

// Where a ray is inside a box, as metres along it: x = enters, y = leaves; x > y = never.
vec2 box_span(vec3 origin, vec3 inv_dir, vec3 lo, vec3 hi) {
    vec3 a = (lo - origin) * inv_dir, b = (hi - origin) * inv_dir;
    vec3 near = min(a, b), far = max(a, b);
    return vec2(max(max(near.x, near.y), max(near.z, 0.0)), min(min(far.x, far.y), far.z));
}

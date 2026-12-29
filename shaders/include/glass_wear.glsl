// Cracks and drops on glass. Both lie on the body and are cut out of space, so they fit any
// shape without a UV set. They only turn the normal and dull the surface: what is seen
// through them is bent by behind_glass.glsl. Needs lighting.glsl and gradient_noise.glsl first.

layout(constant_id = 23) const bool WORN = false;       // set per pipeline, see ScenePassBits

const float BLOW_CELL = 0.55, FARTHEST_CRACK = 0.52;    // metres: one blow in each cell, and how far it reaches
const float CRACK_WIDTH = 0.00045;              // metres
const float KINK = 0.075, SPLINTER = 0.019;     // metres a crack runs straight, and those between its small steps
const float FORK_SLANT = 0.5;                   // a branch leaves its crack by that many metres per metre
const float FACE = 0.011;                       // metres of the broken face seen beside a crack, at most
const float GLINT = 0.012, RIB = 0.0016;        // metres along a crack with one brightness; between two ribs of its face
const float SHARD_TILT = 0.085;
const float RINGS_GROW = 1.75, FIRST_RING = 0.022;      // each ring is that much wider than the one inside it
const float AS_THICK = 0.25;                    // metres off the surface a blow still belongs to it
const float DROP_CELL = 0.021, RUN_WIDTH = 0.034, RUN_LENGTH = 0.30;    // metres
const float DROP_LENS = 0.028;                  // metres of glass that bend light as much as a drop does

vec3 leaning(vec3 tone) { return 2.0 * tone - 1.0; }

// Light on a dark pane: a line far thinner than a pixel still shows.
float hairline(float metres, float width, float pixel) {
    float wide = max(width, 0.7 * pixel);
    return (1.0 - smoothstep(0.4 * wide, wide, metres)) * min(1.0, 12.0 * width / wide);
}

// 0..1: something random at every whole number, and straight lines between them.
float kinked(float at, ivec3 seed) {
    int from = int(floor(at));
    return mix(random_in_cell(seed + ivec3(from, 0, 0)).x, random_in_cell(seed + ivec3(from + 1, 0, 0)).x, fract(at));
}

// `beside` = metres to one side of a crack, `along` = metres on its way. Glass breaks at a slant, so
// the face of the break shows next to the hairline: a band of fine ribs. Each bit of it catches
// the light differently.
float broken(inout vec3 lean, float beside, float along, float width, ivec3 seed, float pixel) {
    vec3 own = random_in_cell(seed + ivec3(0, 5, 0));
    float glint = mix(mix(0.25, 1.0, kinked(along / GLINT, seed + ivec3(0, 6, 0))), 0.75, smoothstep(0.2, 0.6, pixel / GLINT));
    float line = hairline(abs(beside), width, pixel) * glint;
    float into = beside * (own.x < 0.5 ? 1.0 : -1.0) / (FACE * own.y), face = 0.0;
    if (into > 0.0 && into < 1.0) {
        float ribs = mix(kinked(along / RIB, seed + ivec3(0, 7, 0)), 0.5, smoothstep(0.3, 0.8, pixel / RIB));
        face = 0.35 * ribs * (1.0 - into) * (1.0 - into);
    }
    lean += leaning(random_in_cell(seed + ivec3(int(along / GLINT), 8, 0))) * 0.7 * max(line, face);
    return max(line, face);
}

// One blow: spokes run out from it and fork, and chords break what lies between them.
// `away` = from where it hit, `n` = the normal of the body, `seed` = another one per blow.
float blow(inout vec3 lean, vec3 away, vec3 n, float reach, ivec3 seed, float pixel) {
    float r = length(away);
    if (r >= reach || abs(dot(away, n)) > AS_THICK) return 0.0;
    vec3 side = normalize(cross(abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), n));
    float spokes = 9.0 + floor(6.0 * random_in_cell(seed).x), wide = 2.0 * PI * r / spokes;     // metres between two
    float turn = (atan(dot(away, cross(n, side)), dot(away, side)) / (2.0 * PI) + 0.5) * spokes, sector = floor(turn);

    float line = 0.0, shard = sector, left = sector, right = sector + 1.0;
    for (float i = sector - 1.0; i <= sector + 1.0; ++i) {
        ivec3 spoke = seed + ivec3(97 * int(mod(i, spokes)), 17, 3);
        vec3 own = random_in_cell(spoke), branch = random_in_cell(spoke + ivec3(0, 1, 0));
        float at = i + 0.2 + 0.5 * own.x + 0.3 * kinked(r / KINK, spoke + ivec3(0, 2, 0)) + 0.05 * kinked(r / SPLINTER, spoke + ivec3(0, 3, 0));
        float end = reach * (0.35 + 0.65 * own.y), beside = (turn - at) * wide;
        if (r < end) line = max(line, broken(lean, beside, r, CRACK_WIDTH * (1.5 - r / end), spoke, pixel));
        float past = r - FARTHEST_CRACK * mix(0.12, 0.6, branch.x);      // where it forks does not move as it grows
        if (past > 0.0 && past < 0.7 * (end - r + past) * branch.y)
            line = max(line, broken(lean, beside - (branch.z < 0.5 ? past : -past) * FORK_SLANT, r, 0.7 * CRACK_WIDTH, spoke + ivec3(0, 4, 0), pixel));
        if (at <= turn) { shard = i; left = at; }
        else right = min(right, at);
    }
    // chords are straight, so the distance along the middle of the shard counts
    float swing = (turn - 0.5 * (left + right)) * 2.0 * PI / spokes, middle = r * cos(swing);
    vec3 own = random_in_cell(seed + ivec3(int(mod(shard, spokes)), 29, 5));
    float ring = log(max(middle, 1e-4) / FIRST_RING) / log(RINGS_GROW) + own.x, nearest = floor(ring + 0.5);
    ivec3 link = seed + ivec3(97 * int(mod(shard, spokes)), int(nearest), 7);
    if (random_in_cell(link).x < 0.62 && r < 0.75 * reach)
        line = max(line, broken(lean, (ring - nearest) * middle * log(RINGS_GROW), r * sin(swing) + 1.0, CRACK_WIDTH, link, pixel));
    float crushed = 1.0 - smoothstep(0.35, 1.0, r / (0.028 * reach / FARTHEST_CRACK) + 0.5 * gradient_noise(away * 160.0).w);
    vec3 piece = random_in_cell(seed + ivec3(int(mod(shard, spokes)), int(floor(ring)), 11));
    lean += leaning(piece) * SHARD_TILT * (1.0 - r / reach);
    return max(line, crushed);
}

// The smooth normal of the surface in the space of the body. The flat one of each triangle
// would break every line at the edges of a round pane.
vec3 normal_on_body(vec3 body, vec3 world, vec3 normal) {
    vec3 wx = dFdx(world), wy = dFdy(world), wn = cross(wx, wy);
    vec3 bx = dFdx(body), by = dFdy(body);
    return normalize(bx * dot(cross(wy, wn), normal) + by * dot(cross(wn, wx), normal) + cross(bx, by) * dot(wn, normal));
}

// More and more blows as `share` grows, and each goes on spreading. `n` = normal_on_body().
void crack(inout Surface s, vec3 body, vec3 n, float share) {
    vec3 lean = vec3(0.0);
    float pixel = length(fwidth(body));
    float line = 0.0;
    vec3 base = floor(body / BLOW_CELL - 0.5);
    for (int i = 0; i < 8; ++i) {
        ivec3 cell = ivec3(base) + ivec3(i & 1, (i >> 1) & 1, i >> 2);
        vec3 strewn = random_in_cell(cell);
        float late = fract(strewn.x * 7.3 + strewn.y), grown = share - 0.65 * late * late;
        if (grown > 0.0)
            line = max(line, blow(lean, body - (vec3(cell) + strewn) * BLOW_CELL, n, FARTHEST_CRACK * min(0.2 + 1.3 * grown, 1.0), cell * 31, pixel));
    }
    s.normal = normalize(s.normal + lean);
    // the walls of a crack throw light all ways
    s.transparency *= 1.0 - 0.8 * line;
    s.albedo = mix(s.albedo, vec3(0.75, 0.80, 0.80), line);
    s.roughness = mix(s.roughness, 0.35, line);
}

// The surface cuts a ball out of each cell: that is a drop. x = how far inside, 0 = not.
vec4 resting_drops(vec3 body, float share) {
    vec3 cell = floor(body / DROP_CELL), strewn = random_in_cell(ivec3(cell));
    float big = DROP_CELL * mix(0.14, 0.46, strewn.z * strewn.z);
    if (fract(strewn.x * 13.7 + strewn.y * 5.3) > 0.85 * share) return vec4(0.0);
    vec3 middle = (cell + mix(vec3(0.46), vec3(0.54), strewn)) * DROP_CELL, away = (body - middle) / big;
    return vec4(max(1.0 - dot(away, away), 0.0), away);
}

// Heavy ones run down in jerks and draw a tail.
vec4 running_drops(vec3 body, float share) {
    vec2 column = floor(body.xz / RUN_WIDTH);
    vec3 strewn = random_in_cell(ivec3(column.x, 977, column.y));
    float seconds = F.weather.z * mix(0.5, 1.4, strewn.x) + 60.0 * strewn.y;
    float slid = 0.055 * (seconds + 0.75 * sin(seconds * 1.3));
    float along = body.y + slid, part = floor(along / RUN_LENGTH);
    vec3 own = random_in_cell(ivec3(column.x, int(part), column.y));
    if (own.x > 0.6 * share) return vec4(0.0);
    vec3 middle = vec3((column.x + 0.5) * RUN_WIDTH, (part + 0.25) * RUN_LENGTH, (column.y + 0.5) * RUN_WIDTH);
    middle.xz += (own.yz - 0.5) * 0.25 * RUN_WIDTH;
    vec3 away = (vec3(body.x, along, body.z) - middle) / (0.36 * RUN_WIDTH);
    if (away.y > 0.0) {
        float tail = away.y * 0.36 * RUN_WIDTH / (0.7 * RUN_LENGTH);
        away.xz /= max(1.0 - 0.75 * sqrt(tail), 0.05);
        away.y = tail;
    }
    return vec4(max(1.0 - dot(away, away), 0.0), away);
}

// Returns how much farther a drop bends light, in metres.
float add_drops(inout Surface s, vec3 body, float share) {
    float resolved = 1.0 - smoothstep(0.12, 0.5, length(fwidth(body)) / DROP_CELL);
    // where nothing holds them on a level pane they do not run
    float steep = 1.0 - abs(s.normal.y);
    vec4 still = resting_drops(body, share), runs = steep > 0.3 ? running_drops(body, share) : vec4(0.0);
    vec4 drop = runs.x > 0.0 ? runs : still;
    float inside = smoothstep(0.0, 0.12, drop.x) * resolved;
    vec3 round = drop.yzw - s.normal * dot(drop.yzw, s.normal);
    s.normal = normalize(s.normal + 0.85 * round * inside);
    s.roughness = mix(mix(s.roughness, max(s.roughness, 0.10), 0.5 * share), 0.05, inside);
    return DROP_LENS * inside;
}

// `normal` = the smooth one in the world, before any map. `own` holds the cracks and drops
// of this one body, a byte each. Returns add_drops().
float wear_glass(inout Surface s, vec3 body, vec3 world, vec3 normal, uint own) {
    if (!WORN) return 0.0;
    float cracks = max(M.nature.z, float(own & 255u) / 255.0), drops = max(M.nature.w, float((own >> 8) & 255u) / 255.0);
    if (cracks > 0.0) crack(s, body, normal_on_body(body, world, normal), cracks);
    return drops > 0.0 ? add_drops(s, body, drops) : 0.0;
}

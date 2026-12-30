#version 450
#extension GL_GOOGLE_include_directive : require
// Everything about water that is not its surface seen from above the open water:
// the view under it, the line where the eye is half in, the underside, and the
// water of rooms. Rooms keep the open water out, dry or not.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;

// Mirrors UnderwaterUBO in src/rhi_vulkan_underwater.cpp.
layout(set = 1, binding = 2) uniform Water {
    vec4 extent;            // min x, min z, max x, max z of the open water
    vec4 surface;           // level, deep_at, clarity, wave height
    vec4 shallow;           // rgb, motes
    vec4 deep;              // rgb, caustics
    vec4 sea_tile[3];
    vec4 state;             // x = 1 with open water, y = seconds, z = rooms
    vec4 room_lo[16];       // w = level of its water
    vec4 room_hi[16];       // w = clarity
    vec4 room_color[16];    // w = motes
    vec4 room_deep[16];     // w = caustics
} W;

#include "include/sea_shape.glsl"
#include "include/water_rooms.glsl"
#include "include/underwater_look.glsl"

layout(push_constant) uniform Push {
    vec4 view;
} P;

layout(location = 0) out vec4 outColor;

const float FARTHEST = 2000.0;      // metres of a ray that meets nothing
const float CRITICAL = 0.66;        // cosine beyond which the underside only mirrors
const int SEGMENTS = 4;

struct Segment {
    float from, to, metres;         // metres: how much of from..to is water
    float level;
    int room;                       // -1 = the open water
    bool underside, top;            // ends at the surface from below, begins at it from above
};

int rooms() { return int(W.state.z); }
bool room_wet(int i) { return W.room_lo[i].w > W.room_lo[i].y + 0.001; }

Look open_look() {
    return Look(W.shallow.rgb, W.deep.rgb, W.surface.z, W.shallow.w, W.deep.w, W.surface.y);
}

Look look_of(int room) {
    if (room < 0) return open_look();
    float height = max(W.room_hi[room].y - W.room_lo[room].y, 0.1);
    return Look(W.room_color[room].rgb, W.room_deep[room].rgb, W.room_hi[room].w, W.room_color[room].w,
                W.room_deep[room].w, height);
}

bool over_open_water(vec2 at) {
    return W.state.x > 0.5 && all(greaterThanEqual(at, W.extent.xy)) && all(lessThanEqual(at, W.extent.zw));
}

// Height of the open water above a place. The waves move points sideways too, so
// the point that now is here has to be looked for.
float sea_level_at(vec2 at) {
    if (W.surface.w <= 0.0) return W.surface.x;
    vec2 rest = at;
    for (int i = 0; i < 3; ++i) rest = at - sea_moved(rest, 0.001).xz;
    return W.surface.x + sea_moved(rest, 0.001).y;
}

int room_around(vec3 p) {
    for (int i = 0; i < rooms(); ++i)
        if (in_box(p, W.room_lo[i].xyz, W.room_hi[i].xyz)) return i;
    return -1;
}

float surface_hit(vec3 from, vec3 dir) {
    float t = max((W.surface.x - from.y) / dir.y, 0.0);
    for (int i = 0; i < 3; ++i) {
        vec3 p = from + dir * min(t, FARTHEST);
        t = max((sea_level_at(p.xz) - from.y) / dir.y, 0.0);
    }
    return t;
}

// The open water along a ray, beginning where the ray has left the rooms it starts in.
bool open_segment(vec3 o, vec3 d, vec3 inv, float far, out Segment s) {
    float from = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        int inside = room_around(o + d * from);
        if (inside >= 0) from = box_span(o, inv, W.room_lo[inside].xyz, W.room_hi[inside].xyz).y + 0.002;
    }
    vec3 start = o + d * from;
    if (from >= far || !over_open_water(start.xz) || start.y >= sea_level_at(start.xz)) return false;
    float to = far;
    bool underside = false;
    if (d.y > 1e-4) {
        float up = from + surface_hit(start, d);
        underside = up < far;
        to = min(to, up);
    }
    float metres = to - from;
    for (int i = 0; i < rooms(); ++i) {
        vec2 span = box_span(o, inv, W.room_lo[i].xyz, W.room_hi[i].xyz);
        metres -= max(min(span.y, to) - max(span.x, from), 0.0);
    }
    s = Segment(from, to, max(metres, 0.0), W.surface.x, -1, underside, false);
    return true;
}

bool room_segment(int i, vec3 o, vec3 d, vec3 inv, float far, out Segment s) {
    if (!room_wet(i)) return false;
    float level = W.room_lo[i].w;
    vec2 span = box_span(o, inv, W.room_lo[i].xyz, vec3(W.room_hi[i].x, level, W.room_hi[i].z));
    if (span.x >= min(span.y, far)) return false;
    float to = min(span.y, far);
    vec3 in_at = o + d * span.x, out_at = o + d * to;
    bool top = d.y < 0.0 && o.y > level && in_at.y > level - 0.01;
    bool underside = d.y > 0.0 && span.y < far && out_at.y > level - 0.01;
    s = Segment(span.x, to, to - span.x, level, i, underside, top);
    return true;
}

vec3 ripple_normal(vec2 at, float t) {
    vec2 slope = vec2(cos(at.x * 4.1 + t * 1.7) + cos((at.x + at.y) * 2.3 - t * 1.3),
                      cos(at.y * 3.7 - t * 1.5) + cos((at.x - at.y) * 2.9 + t * 1.9));
    return normalize(vec3(-slope.x * 0.025, 1.0, -slope.y * 0.025));
}

vec3 surface_normal(int room, vec2 at) {
    if (room >= 0 || W.surface.w <= 0.0) return ripple_normal(at, W.state.y);
    const float STEP = 0.25;
    float h = sea_level_at(at);
    vec2 slope = vec2(sea_level_at(at + vec2(STEP, 0.0)) - h, sea_level_at(at + vec2(0.0, STEP)) - h) / STEP;
    return normalize(vec3(-slope.x, 1.0, -slope.y));
}

// From below, what is above shows in a round window; around it the surface mirrors.
vec3 underside(vec3 behind, Segment s, vec3 o, vec3 d, Look look) {
    vec3 at = o + d * s.to, n = surface_normal(s.room, at.xz);
    float window = smoothstep(CRITICAL - 0.04, CRITICAL + 0.06, dot(d, n));
    vec2 uv = (gl_FragCoord.xy + n.xz * 40.0 * P.view.w / 1080.0) / vec2(textureSize(uScene, 0));
    vec3 through = textureLod(uScene, uv, 0.0).rgb;
    // behind the window lies what was drawn, unless it is nearer than the surface
    if (!no_surface(textureLod(uDepth, uv, 0.0).r) && length(world_at(uv * vec2(textureSize(uDepth, 0)),
        textureLod(uDepth, uv, 0.0).r, P.view) - o) < s.to) through = behind;
    vec3 mirrored = water_light(look, 1.0) * 0.8;
    return mix(mirrored, through, window);
}

// Seen from above a room's water: the light the surface throws back.
vec3 top_mirror(vec3 below, Segment s, vec3 o, vec3 d) {
    vec3 at = o + d * s.from, n = ripple_normal(at.xz, W.state.y);
    float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(dot(-d, n), 0.0, 1.0), 5.0);
    vec3 r = reflect(d, n);
    vec3 above = mix(F.ground_color.rgb, F.sky_color.rgb, clamp(r.y, 0.0, 1.0)) * F.sky_color.w + 0.03;
    float glint = pow(clamp(dot(r, normalize(F.sun_dir.xyz)), 0.0, 1.0), 200.0);
    return mix(below, above + F.sun_color.rgb * F.sun_dir.w * glint * 0.2, fresnel);
}

vec3 pass_through(vec3 color, Segment s, vec3 o, vec3 d, float far, bool hits) {
    Look look = look_of(s.room);
    vec3 end = o + d * s.to;
    if (hits && s.to >= far - 0.01) color = caustics_on(color, look, end, s.level - end.y, W.state.y);
    if (s.underside) color = underside(color, s, o, d, look);
    // the light we get back comes from the stretch we can see, not from the middle
    // of a ray that runs on for kilometres
    float down = s.level - (o.y + d.y * (s.from + min(s.to - s.from, look.clarity) * 0.5));
    color = through_water(color, look, s.metres, down);
    if (s.top) color = top_mirror(color, s, o, d);
    if (look.motes > 0.0)
        color += water_light(look, down) * 6.0 * look.motes * specks(o, d, s.from, s.to, W.state.y);
    return color;
}

// A dark rim where the surface cuts the glass of the eye.
vec3 water_line(vec3 color, vec3 o) {
    int room = room_around(o);
    float level;
    if (room >= 0) {
        if (!room_wet(room)) return color;
        level = W.room_lo[room].w;
    } else {
        if (!over_open_water(o.xz)) return color;
        level = sea_level_at(o.xz);
    }
    float over = o.y - level, width = max(fwidth(over), 1e-6);
    return color * mix(0.5, 1.0, smoothstep(0.0, 5.0 * width, abs(over)));
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(uDepth, pixel, 0).r;
    vec3 o = world_at(gl_FragCoord.xy, NEAR_DEPTH, P.view), end = world_at(gl_FragCoord.xy, depth, P.view);
    vec3 d = normalize(end - o);
    bool hits = !no_surface(depth);
    float far = hits ? length(end - o) : FARTHEST;
    vec3 inv = 1.0 / mix(d, vec3(1e-6), lessThan(abs(d), vec3(1e-6)));
    vec3 color = texelFetch(uScene, pixel, 0).rgb;

    Segment found[SEGMENTS];
    int count = 0;
    Segment s;
    if (open_segment(o, d, inv, far, s)) found[count++] = s;
    for (int i = 0; i < rooms() && count < SEGMENTS; ++i)
        if (room_segment(i, o, d, inv, far, s)) found[count++] = s;
    // the farthest water first, what is nearer lies over it
    for (int done = 0; done < count; ++done) {
        int next = -1;
        for (int i = 0; i < count; ++i)
            if (found[i].from >= 0.0 && (next < 0 || found[i].from > found[next].from)) next = i;
        color = pass_through(color, found[next], o, d, far, hits);
        found[next].from = -1.0 - found[next].from;
    }
    outColor = vec4(water_line(color, o), 1.0);
}

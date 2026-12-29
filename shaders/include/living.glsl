// What people are made of. Skin lets light in and out again beside the place where it
// went in, red the furthest; hair mirrors along its strands; an eye is wet; cloth has a
// nap that catches light at the edge. How they look close up
// is living_surface.glsl.

#include "nature.glsl"

const vec3  SKIN_WRAP = vec3(0.32, 0.13, 0.08);         // how far light creeps around, per colour
const float EYE_WRAP = 0.2, HAIR_WRAP = 0.45, CLOTH_WRAP = 0.12;
const float SKIN_DEPTH = 0.012;                         // metres that thin parts are lit through
const float SECOND_LOBE = 0.6, SECOND_SHARE = 0.09;      // the oily film: share and narrowness

struct Living {
    int   kind;         // 0 = nothing of all this
    float moisture;     // 0..1
    vec3  strand;       // hair: along it
};

const Living LIFELESS = Living(0, 0.0, vec3(0.0));

vec3 wrap_of(Living l) {
    if (l.kind == SKIN) return SKIN_WRAP;
    return vec3(l.kind == EYE ? EYE_WRAP : l.kind == HAIR ? HAIR_WRAP : l.kind == CLOTH ? CLOTH_WRAP : 0.0);
}

// Lambert's cosine, reaching around the edge without giving out more light than came in.
vec3 soft_cosine(Living l, float ndl) {
    vec3 w = wrap_of(l);
    return max(ndl + w, 0.0) / ((1.0 + w) * (1.0 + w));
}

// Where light that enters at the edge of the shadow came in: a little towards the lamp.
vec3 entry_point(Living l, vec3 world, vec3 N, vec3 L, float ndl) {
    return l.kind == SKIN ? world + (L + 0.4 * N) * (SKIN_DEPTH * (1.0 - smoothstep(0.0, 0.35, ndl))) : world;
}

// The edge of a shadow on skin is red: that light came through the skin.
vec3 shadow_tint(Living l, float visible) {
    return l.kind == SKIN ? vec3(pow(visible, 0.62), visible, pow(visible, 1.1)) : vec3(visible);
}

vec3 occlusion_tint(Living l, float open) { return l.kind == SKIN ? pow(vec3(open), vec3(0.92, 0.985, 1.0)) : vec3(open); }

// Strands mirror into a cone around themselves (J. Kajiya and T. Kay, "Rendering Fur
// with Three Dimensional Textures"): the cone off the surface, and the wider one that
// went through the hair and comes out nearer to the root.
float strand_gloss(vec3 strand, vec3 N, vec3 H, float a) {
    vec3 first = normalize(strand + 0.10 * N), second = normalize(strand - 0.16 * N);
    float c1 = dot(first, H), c2 = dot(second, H), power = 2.0 / max(a, 0.03);
    float s1 = pow(max(1.0 - c1 * c1, 0.0), 0.5 * power), s2 = pow(max(1.0 - c2 * c2, 0.0), 0.22 * power);
    return 0.17 * sqrt(power) * (s1 + 0.3 * s2);
}

// A card of hair is flat, the strands on it are round: seen from its edge it would mirror
// like glass, they do not.
float gleam_left(Living l, float ndv) { return l.kind == HAIR ? 0.1 + 0.9 * smoothstep(0.1, 0.75, ndv) : 1.0; }

// More light of the nap the flatter one looks at it.
float nap(Living l, float ndv) {
    float edge = 1.0 - ndv;
    return 1.0 + (l.kind == CLOTH ? 0.8 : l.kind == SKIN ? 0.18 : 0.0) * edge * edge * edge;
}

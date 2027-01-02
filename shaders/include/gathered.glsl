// How the sum of a gathered picture is stored (shaders/gather.frag) and read.

#include "broken_number.glsl"

float amount_of(vec3 light) { return dot(light, vec3(0.2126, 0.7152, 0.0722)); }

// How bright one frame's pixel counts: at most `most` in its brightest channel.
// What holds no number counts as black: one such pixel would be a hole in the picture.
float held_amount(vec3 light, float most) {
    if (broken_number(light)) return 0.0;
    return amount_of(light) * min(1.0, most / max(max(light.r, max(light.g, light.b)), 1e-6));
}

// The sum with each frame's glaring pixels held at white.
vec3 held_light(vec4 sum) { return sum.rgb * (sum.a / max(amount_of(sum.rgb), 1e-6)); }

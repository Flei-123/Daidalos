// How the sum of a gathered picture is stored (shaders/gather.frag) and read.

float amount_of(vec3 light) { return dot(light, vec3(0.2126, 0.7152, 0.0722)); }

// The sum with each frame's glaring pixels held at white.
vec3 held_light(vec4 sum) { return sum.rgb * (sum.a / max(amount_of(sum.rgb), 1e-6)); }

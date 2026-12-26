#ifndef NOISE_GLSL
#define NOISE_GLSL     // both lighting.glsl and screen_effect.glsl bring it in
#ifndef NOISE_PLACE
#define NOISE_PLACE gl_FragCoord.xy     // a vertex stage has no pixel and names something else
#endif
// Noise with the least error when 4x4 pixels, or many pictures of it, are averaged
// (J. Jimenez, "Interleaved Gradient Noise").
float interleaved_noise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// Moves the pattern so that pictures averaged with each other do not repeat it.
const float NOISE_PER_PICTURE = 5.588238;
#endif

// Sine and cosine as plain arithmetic: thousands of waves turn every tick, and a call
// into the C library per wave could not become vector code.
#ifndef DAI_SEA_SINE_HPP
#define DAI_SEA_SINE_HPP

namespace daisea {

// `rounds` in 0..1, 1 = once around. Off by less than 2e-6.
inline void sine_cosine(float rounds, float *sine, float *cosine) {
    const float TAU = 6.28318531f;
    // to -1/4..1/4, where the series are short; the other half of the circle is negative
    const float nearest = (float)(int)(rounds * 2.0f + 0.5f);
    const float x = (rounds - nearest * 0.5f) * TAU, x2 = x * x;
    const float sign = 1.0f - 2.0f * (nearest - 2.0f * (float)(int)(nearest * 0.5f));
    *sine = sign * x * (1.0f + x2 * (-1.66666667e-1f + x2 * (8.33333333e-3f + x2 * (-1.98412698e-4f +
                    x2 * (2.75573192e-6f - x2 * 2.50521084e-8f)))));
    *cosine = sign * (1.0f + x2 * (-0.5f + x2 * (4.16666667e-2f + x2 * (-1.38888889e-3f +
                      x2 * (2.48015873e-5f + x2 * (-2.75573192e-7f + x2 * 2.08767570e-9f))))));
}

}  // namespace daisea

#endif

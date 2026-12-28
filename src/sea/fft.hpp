// An inverse Fourier transform of a square of waves, small and always the same size.
#ifndef DAI_SEA_FFT_HPP
#define DAI_SEA_FFT_HPP

namespace daisea {

const int SIDE = 128;               // waves and samples per side
const int CELLS = SIDE * SIDE;

// Two planes instead of pairs: the compiler turns every row into vector code.
struct Plane {
    alignas(32) float re[CELLS];
    alignas(32) float im[CELLS];
};

// In: the wave (i, j) at [i * SIDE + j], i along x and j along z, negative ones in the
// upper half. Out: the sum of all e^(+i k x) at the place (x, z), at [z * SIDE + x].
void to_places(Plane *plane);

}  // namespace daisea

#endif

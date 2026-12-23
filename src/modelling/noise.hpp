// Seeded 3D noise. Integer hashing only: no clock, no std::rand, so the same
// recipe gives the same surface on every run.
#ifndef DAI_MODELLING_NOISE_HPP
#define DAI_MODELLING_NOISE_HPP

#include "mesh.hpp"

#include <cstdint>

namespace daimodel {

uint32_t hash3(int x, int y, int z, uint32_t seed);
double   hash01(uint32_t value);                       /* 0..1 */

double gradient_noise(V3 p, uint32_t seed);            /* about -1..1 */
double fbm(V3 p, int octaves, uint32_t seed);          /* about -1..1 */
double ridged(V3 p, int octaves, uint32_t seed);       /* 0..1, sharp crests */

struct Cell {
    double   f1 = 0;   /* distance to the nearest feature point   */
    double   f2 = 0;   /* distance to the second nearest          */
    uint32_t id = 0;   /* stable identity of the nearest cell     */
    V3       point;    /* that nearest feature point              */
};
Cell voronoi(V3 p, uint32_t seed);

double smoothstep(double lo, double hi, double x);

} // namespace daimodel

#endif

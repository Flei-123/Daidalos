// The light that hangs in the air, for everything that moves.
#ifndef DAI_LIGHT_PROBES_HPP
#define DAI_LIGHT_PROBES_HPP

#include "tracer.hpp"

namespace dailight {

ProbeGrid bake_probes(const BakeScene &scene, const Tracer &tracer, const LightPoints &points,
                      const std::vector<Rgb> &leaving);

} // namespace dailight

#endif

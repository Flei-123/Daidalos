// What a shot's tracks do to the loaded scene at one moment. Shared by the film
// renderer (stage.cpp) and the sequence in the running game (live/).
#ifndef DAI_FILM_MOMENT_HPP
#define DAI_FILM_MOMENT_HPP

#include "bindings.hpp"

#include <string>
#include <vector>

namespace daifilm {

// Where a node stands right now, for "@Node".
bool node_place(const std::string &name, float out[3]);

// The scene's own environment text of the node the env.* tracks edit, "" without one.
std::string environment_of(const std::vector<Binding> &bindings);

// Writes properties, poses, aims and the environment. `local` is the shot time
// of the tracks, `simulated` the seconds skinned clips have run.
void apply_bindings(const std::vector<Binding> &bindings, const std::string &environment, double local,
                    double simulated);

// The fx.* tracks as "key=value" pairs, each with a leading space.
std::string effect_values(const std::vector<Binding> &bindings, double local);

}  // namespace daifilm

#endif

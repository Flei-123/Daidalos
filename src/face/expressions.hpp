// Ready made expressions, as sums of the channels in dai_face.h.
#ifndef DAI_FACE_EXPRESSIONS_HPP
#define DAI_FACE_EXPRESSIONS_HPP

#include "dai_face.h"

#include <array>
#include <string>
#include <vector>

namespace daiface {

using Channels = std::array<float, DAI_FACE_CHANNEL_COUNT>;

const char *channel_name(size_t index);
int channel_named(const std::string &name);        // -1 = none

std::vector<std::string> expression_names();
// Adds `amount` of the expression. false = there is none of that name.
bool add_expression(const std::string &name, float amount, Channels *out);

}  // namespace daiface

#endif

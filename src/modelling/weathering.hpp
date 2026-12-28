// Weather and use as ready made layers: rust, wet, oil. Each is a file of layers as a recipe
// writes them (weathering/*.inc) with masks that follow the shape (form.hpp).
#ifndef DAI_MODELLING_WEATHERING_HPP
#define DAI_MODELLING_WEATHERING_HPP

#include "material.hpp"

namespace daimodel {

/* { "layers": [...] } of that name; an unknown one is an error that lists them. */
bool open_weathering(const std::string &name, daijson::Document &out, std::string *err);

/* A layer of a preset as asked for. `amount` 1 is as strong as it is written, `size` times
 * all its lengths, another `seed` lays it elsewhere. */
void weather(Layer &layer, double amount, double size, uint32_t seed);

} // namespace daimodel

#endif

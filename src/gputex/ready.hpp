// Textures of a scene that is being loaded, finished on many threads and waiting in
// memory for the one that hands them to the GPU.
#ifndef DAI_GPUTEX_READY_HPP
#define DAI_GPUTEX_READY_HPP

#include "texture_data.hpp"

#include <string>

namespace gputex {

/* False when too much is waiting already; it comes from disk then. */
bool ready_put(const std::string &key, TextureData &&texture);
/* Each is there once. */
bool ready_take(const std::string &key, TextureData *out);
/* What nobody asked for, when loading is over. */
void ready_clear();

} // namespace gputex

#endif

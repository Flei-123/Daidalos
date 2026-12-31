// The compressed textures of a game, made once at export instead of in every visitor's browser.
#ifndef DAI_AGENT_EXPORT_TEXTURE_PACK_HPP
#define DAI_AGENT_EXPORT_TEXTURE_PACK_HPP

#include <string>

namespace daiagent {

// Starts `runtime` on `archive` to fill a texture cache and writes textures.pack plus
// manifest.json into `folder`. Returns the number of textures; `warning` says why it is 0.
unsigned pack_textures(const std::string &runtime, const std::string &archive, const std::string &folder,
                       std::string *warning);

}  // namespace daiagent

#endif

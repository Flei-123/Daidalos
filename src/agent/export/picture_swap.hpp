// The source pictures of a game whose compressed form is in the texture pack leave the archive;
// a reference takes their place (gputex/reference.hpp). Half of a download was these pictures.
#ifndef DAI_AGENT_EXPORT_PICTURE_SWAP_HPP
#define DAI_AGENT_EXPORT_PICTURE_SWAP_HPP

#include <string>

namespace daiagent {

// Rewrites `archive` for the textures of `cache`. False leaves the archive as it was.
bool swap_in_references(const std::string &archive, const std::string &cache, std::string *err);

}  // namespace daiagent

#endif

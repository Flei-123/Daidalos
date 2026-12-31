// A game as a folder of files a web server can hand out.
#ifndef DAI_AGENT_EXPORT_WEB_EXPORT_HPP
#define DAI_AGENT_EXPORT_WEB_EXPORT_HPP

#include "../session.hpp"

#include "dai_project.h"

#include <string>

namespace daiagent {

struct WebExport {
    std::string folder;         // written
    std::string player;         // the built web player (tools/web/build_player.sh)
    std::string runtime;        // native runtime that prepares the textures
};

// On success `out` tells what was written; a game whose textures could not be prepared still
// exports, loads slower and says so in `out`.
Result export_web(dai_project *project, const WebExport &job, Json *out);

}  // namespace daiagent

#endif

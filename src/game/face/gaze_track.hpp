// What every face has looked at lately, noted tick by tick: the pose turns from one to
// the next over time, in the running game and in a film alike.
#ifndef DAI_GAME_GAZE_TRACK_HPP
#define DAI_GAME_GAZE_TRACK_HPP

#include "dai_doc.h"

#include <map>
#include <string>
#include <vector>

namespace daigame {

struct GazeChange {
    std::string target;         // face.look: a node, "camera" or ""
    double at = 0;              // land seconds it was first seen
};

// Oldest first, the last one is what is looked at now.
using GazeTracks = std::map<dai_node, std::vector<GazeChange>>;

void note_gaze(std::vector<GazeChange> *track, const char *target, double now);

}  // namespace daigame

#endif

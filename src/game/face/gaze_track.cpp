#include "gaze_track.hpp"

#include "face/bearing.hpp"

namespace daigame {
namespace {

const double SINCE_EVER = -1e9;

}  // namespace

void note_gaze(std::vector<GazeChange> *track, const char *target, double now) {
    if (track->empty()) track->push_back({ target, SINCE_EVER });
    else if (track->back().target != target) track->push_back({ target, now });
    // an earlier target only shows while the turn away from the one after it lasts
    while (track->size() > 1 && now - (*track)[1].at > daiface::GAZE_MEMORY) track->erase(track->begin());
}

}  // namespace daigame

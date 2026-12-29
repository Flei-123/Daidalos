// Animation clips written as data: explicit keys or repeating waves per joint.
#ifndef DAI_MODELLING_CLIPS_HPP
#define DAI_MODELLING_CLIPS_HPP

#include "skeleton.hpp"

#include <array>

namespace daimodel {

struct Track {
    int                joint = 0;
    bool               rotation = true;   /* else translation */
    std::vector<float> times;
    std::vector<float> values;            /* quaternions, or positions */
};

/* How far a shape of the face ("jawOpen", "viseme_aa") is in use, 0..1. */
struct FaceTrack {
    std::string        shape;
    std::vector<float> times, values;
};

struct Clip {
    std::string        name;
    double             duration = 1;
    std::vector<Track> tracks;
    std::vector<FaceTrack> faces;
    bool               loop = true;
    double             speed_x = 0, speed_z = 0;   /* m/s the figure travels with an on-the-spot loop */
    std::vector<uint8_t> contacts;       /* planted feet per frame, library motions only */
};

/* Rotations are in degrees about model axes (bind pose has no joint rotation),
 * translations are offsets from the bind position. A track on a "*_l" joint is
 * mirrored onto its "*_r" twin unless the clip says "mirror": false; the twin
 * runs "twin_phase" of the clip ahead (0.5 = steps). A clip with "motion" takes
 * it from the library instead (src/motion); `floor` is the ground height. */
bool read_clips(const Json *list, const Skeleton &skeleton, double floor, std::vector<Clip> &out, std::string *err);

} // namespace daimodel

#endif

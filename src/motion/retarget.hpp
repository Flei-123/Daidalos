// Puts a stored motion onto a figure of any proportions.
#ifndef DAI_MOTION_RETARGET_HPP
#define DAI_MOTION_RETARGET_HPP

#include "motion.hpp"

namespace daimotion {

struct NodeTrack {
    int                node = 0;          /* rig node */
    bool               rotation = true;   /* else translation */
    std::vector<float> times, values;     /* local to the node's parent */
};

/* How well the result stands, in centimetres on this figure. */
struct Quality {
    double slide_cm = 0;         /* a planted foot moving over the floor */
    double sink_cm = 0;          /* deepest sole point below the floor */
    double loop_jump_cm = 0;     /* joint step over the seam, beyond the usual step */
};

struct Retargeted {
    double                 duration = 0;
    bool                   loop = false;
    double                 speed_x = 0, speed_z = 0;   /* m/s the figure has to travel */
    std::vector<uint8_t>   contacts;                   /* per frame, which feet are planted */
    std::vector<NodeTrack> tracks;
    Quality                quality;
    /* per frame, how far the hips are from the rest pose, model space metres */
    std::vector<V3>        path;
};

bool retarget(const Motion &motion, const Rig &figure, Retargeted &out, std::string *err);

} // namespace daimotion

#endif

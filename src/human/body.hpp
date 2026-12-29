// Sliders -> a body: shaped, sized, with bones.
#ifndef DAI_HUMAN_BODY_HPP
#define DAI_HUMAN_BODY_HPP

#include "rig.hpp"
#include "sliders.hpp"

namespace daihuman {

struct Body {
    const Pack     *pack = nullptr;
    std::vector<V3> points;        /* every point of the pack, published pose, metres */
    Rig             rig;
    double          height = 0;    /* sole to crown, metres */
    double          head_scale = 1;    /* against the average head, for the shapes of the face */
};

bool make_body(const Pack &pack, const Person &person, Body *out, std::string *err);

} // namespace daihuman

#endif

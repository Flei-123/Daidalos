// The text of a STEP file while it grows: numbered entities and the few that every
// layer needs. step_solid.* writes exact solids with it, step.cpp products.
#ifndef DAI_CAD_STEP_TEXT_HPP
#define DAI_CAD_STEP_TEXT_HPP

#include "../geometry.hpp"

#include <string>
#include <vector>

namespace daicad {

std::string step_real(double v);
std::string step_quoted(const std::string &text);
std::string step_ref(int id);
std::string step_list(const std::vector<int> &ids);

class StepText {
public:
    /* Returns the number other entities refer to it by. */
    int add(const std::string &entity);
    int point(V3 p);
    int direction(V3 d);
    int placement(V3 at, V3 axis, V3 x);

    const std::string &data() const { return data_; }

private:
    std::string data_;
    int last_ = 0;
};

}  // namespace daicad

#endif

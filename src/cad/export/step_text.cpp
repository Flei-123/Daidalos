#include "step_text.hpp"

#include <cstdio>

namespace daicad {

std::string step_real(double v) {
    if (std::fabs(v) < 1e-11) v = 0;
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.12G", v);
    std::string s = buffer;
    /* A real of this format always has its decimal point. */
    if (s.find('.') == std::string::npos) {
        const size_t e = s.find('E');
        s.insert(e == std::string::npos ? s.size() : e, ".");
    }
    return s;
}

std::string step_quoted(const std::string &text) {
    std::string s = "'";
    for (char c : text) {
        if (c == '\'') s += "''";
        else s += (c >= 32 && c < 127 && c != '\\') ? c : '_';
    }
    return s + "'";
}

std::string step_ref(int id) { return "#" + std::to_string(id); }

std::string step_list(const std::vector<int> &ids) {
    std::string s = "(";
    for (size_t i = 0; i < ids.size(); ++i) s += (i ? "," : "") + step_ref(ids[i]);
    return s + ")";
}

int StepText::add(const std::string &entity) {
    data_ += step_ref(++last_) + "=" + entity + ";\n";
    return last_;
}

int StepText::point(V3 p) {
    return add("CARTESIAN_POINT('',(" + step_real(p.x) + "," + step_real(p.y) + "," + step_real(p.z) + "))");
}

int StepText::direction(V3 d) {
    return add("DIRECTION('',(" + step_real(d.x) + "," + step_real(d.y) + "," + step_real(d.z) + "))");
}

int StepText::placement(V3 at, V3 axis, V3 x) {
    const int p = point(at), a = direction(axis), r = direction(x);
    return add("AXIS2_PLACEMENT_3D(''," + step_ref(p) + "," + step_ref(a) + "," + step_ref(r) + ")");
}

}  // namespace daicad

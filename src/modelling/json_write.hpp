// Just enough JSON output for the reports.
#ifndef DAI_MODELLING_JSON_WRITE_HPP
#define DAI_MODELLING_JSON_WRITE_HPP

#include "mesh.hpp"

#include <cstdio>
#include <string>

namespace daimodel {

inline std::string json_number(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
}

inline std::string json_point(V3 p) {
    return "[" + json_number(p.x) + "," + json_number(p.y) + "," + json_number(p.z) + "]";
}

inline std::string json_string(const std::string &s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (static_cast<unsigned char>(c) < 0x20) out += ' ';
        else out += c;
    }
    return out + "\"";
}

} // namespace daimodel

#endif

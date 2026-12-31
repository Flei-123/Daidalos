// Reads the files the CAD kernel wrote, without the kernel's own writers.
#ifndef DAI_TEST_CAD_FILES_HPP
#define DAI_TEST_CAD_FILES_HPP

#include "cad/cad.hpp"
#include "dai_temp_dir.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

namespace daicad {
namespace test {

struct Folder {
    dai::TempDir dir{ "dai-test-cad" };
    std::string file(const std::string &name) const { return dir.file(name); }
};

inline std::string slurp(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

inline size_t count_of(const std::string &text, const std::string &word) {
    size_t n = 0;
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) ++n;
    return n;
}

/* Every reference resolves, every edge is used once each way, nothing of the
 * solid is missing. "" when all holds. */
inline std::string check_step(const std::string &path, const Brep &brep) {
    std::istringstream in(slurp(path));
    std::map<int, std::string> entities;
    std::string line;
    bool closed = false;
    while (std::getline(in, line)) {
        if (line == "END-ISO-10303-21;") closed = true;
        int id = 0;
        if (line.size() > 1 && line[0] == '#' && std::sscanf(line.c_str(), "#%d=", &id) == 1)
            entities[id] = line.substr(line.find('=') + 1);
    }
    if (!closed) return "has no end";
    std::map<int, std::pair<int, int>> uses;    /* edge -> forward, backward */
    size_t faces = 0, edges = 0;
    for (const auto &e : entities) {
        for (size_t at = e.second.find('#'); at != std::string::npos; at = e.second.find('#', at + 1))
            if (!entities.count(std::atoi(e.second.c_str() + at + 1))) return "refers to a missing entity";
        if (e.second.rfind("ADVANCED_FACE(", 0) == 0) ++faces;
        if (e.second.rfind("EDGE_CURVE(", 0) == 0) ++edges;
        if (e.second.rfind("ORIENTED_EDGE(", 0) == 0) {
            const int edge = std::atoi(e.second.c_str() + e.second.find('#') + 1);
            (e.second.find(".T.") != std::string::npos ? uses[edge].first : uses[edge].second)++;
        }
    }
    if (faces != brep.faces.size() || edges != brep.edges.size() || uses.size() != edges) return "lost faces or edges";
    for (const auto &u : uses)
        if (u.second.first != 1 || u.second.second != 1) return "has an edge that is not shared by two faces";
    return "";
}

/* Binary, watertight, and as much volume as the exact solid within `relative`. */
inline std::string check_stl(const std::string &path, double volume, double relative) {
    const std::string data = slurp(path);
    uint32_t count = 0;
    if (data.size() < 84) return "is too short";
    std::memcpy(&count, data.data() + 80, 4);
    if (data.size() != 84 + (size_t)count * 50) return "has the wrong length";
    std::map<std::string, int> sides;           /* directed edge -> uses */
    double sum = 0;
    for (uint32_t t = 0; t < count; ++t) {
        float v[9];
        std::memcpy(v, data.data() + 84 + (size_t)t * 50 + 12, sizeof(v));
        std::string corner[3];
        for (int i = 0; i < 3; ++i) corner[i].assign((const char *)&v[3 * i], 12);
        for (int i = 0; i < 3; ++i) ++sides[corner[i] + corner[(i + 1) % 3]];
        sum += dot(v3(v[0], v[1], v[2]), cross(v3(v[3], v[4], v[5]), v3(v[6], v[7], v[8]))) / 6;
    }
    for (const auto &s : sides) {
        const auto back = sides.find(s.first.substr(12) + s.first.substr(0, 12));
        if (back == sides.end() || back->second != s.second) return "is not watertight";
    }
    if (std::fabs(sum - volume) > relative * volume) return "holds " + std::to_string(sum) + " mm^3";
    return "";
}

}  // namespace test
}  // namespace daicad

#endif

#include "pack_build.hpp"

#include "text_lines.hpp"

#include "../dai_json.hpp"
#include "../dai_parallel.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

namespace {

const double METRES = 0.1;              /* the files count in decimetres */
const size_t MOST_POINTS = 65535;       /* vertex numbers are 16 bit in a Pack */

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

bool contains(const std::string &text, const char *word) { return text.find(word) != std::string::npos; }

/* People here are adults and dressed: shapes of children and of what clothes cover
 * for good never enter the pack. */
bool is_wanted(const std::string &file) {
    for (const char *word : { "-baby", "-child", "/genitals/", "/images/", "expression/" })
        if (contains(file, word)) return false;
    return true;
}

/* "targets/faceunits/jawOpen.target" -> "face/jawOpen" */
std::string shape_name(const std::string &file) {
    const std::string head = "targets/", tail = ".target";
    const std::string name = file.substr(head.size(), file.size() - head.size() - tail.size());
    for (const char *folder : { "faceunits/", "visemes/" })
        if (name.compare(0, std::strlen(folder), folder) == 0) return "face/" + name.substr(std::strlen(folder));
    return contains(name, "/") ? name : "creature/" + name;
}

bool read_shape(const Bytes &file, size_t points, Shape *out) {
    std::vector<std::pair<uint16_t, V3>> moves;
    double most = 0;
    bool ok = true;
    for_lines(file, [&](const char *begin, const char *end) {
        Words words(begin, end);
        const double vertex = words.number();
        const double x = words.number(), y = words.number(), z = words.number();
        ok = ok && vertex >= 0 && vertex < double(points);
        if (!ok || (x == 0 && y == 0 && z == 0)) return;
        most = std::max({ most, std::fabs(x), std::fabs(y), std::fabs(z) });
        moves.push_back({ uint16_t(vertex), daimodel::v3(x, y, z) });
    });
    if (!ok) return false;
    std::stable_sort(moves.begin(), moves.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    const double step = most > 0 ? most / 32767 : 1;
    out->step = float(step * METRES);
    for (const auto &m : moves) {
        out->vertex.push_back(m.first);
        for (double d : { m.second.x, m.second.y, m.second.z }) out->move.push_back(int16_t(std::lround(d / step)));
    }
    return true;
}

bool add_shapes(const Archive &from, Pack *out, std::string *why) {
    std::vector<std::string> files;
    for (const std::string &name : from.names("targets/", ".target")) if (is_wanted(name)) files.push_back(name);
    const size_t before = out->shapes.size();
    out->shapes.resize(before + files.size());
    std::vector<std::string> wrong(files.size());
    daipar::for_rows(int(files.size()), [&](int i) {
        Bytes text;
        Shape &s = out->shapes[before + size_t(i)];
        s.name = shape_name(files[size_t(i)]);
        if (!from.read(files[size_t(i)], &text, &wrong[size_t(i)])) return;
        if (!read_shape(text, out->points.size(), &s)) wrong[size_t(i)] = files[size_t(i)] + " names a vertex the body does not have";
    }, 1);
    for (const std::string &w : wrong) if (!w.empty()) return fail(why, w);
    return true;
}

bool read_bones(const Bytes &file, size_t points, Pack *out, std::string *why) {
    daijson::Document doc;
    if (!doc.parse(reinterpret_cast<const char *>(file.data()), file.size(), why)) return false;
    const daijson::Value *bones = doc.root()->get("weights");
    if (!bones) return fail(why, "the weights file has no weights");
    for (const daijson::Member &bone : bones->members)
        for (const daijson::Value *pair : bone.value->items) {
            const int vertex = pair->size() == 2 ? pair->at(0)->integer() : -1;
            if (vertex < 0 || size_t(vertex) >= points) return fail(why, "weights: " + bone.key + " holds a vertex the body does not have");
            out->bones[bone.key].push_back({ uint16_t(vertex), float(pair->at(1)->num()) });
        }
    return true;
}

} // namespace

bool read_obj(const Bytes &file, ObjMesh *out, std::string *why) {
    std::string group = "mesh";
    bool ok = true;
    for_lines(file, [&](const char *begin, const char *end) {
        Words words(begin, end);
        const std::string kind = words.next();
        if (kind == "g" || kind == "o") { const std::string name = words.next(); if (kind == "g" && !name.empty()) group = name; }
        else if (kind == "v") {
            const double x = words.number(), y = words.number(), z = words.number();
            out->points.push_back(daimodel::v3(x * METRES, y * METRES, z * METRES));
        } else if (kind == "vt") {
            const double u = words.number(), v = words.number();
            out->uvs.push_back(Uv{ { float(u), float(1 - v) } });
        } else if (kind == "f") {
            Quad q{};
            int corners = 0;
            for (; !words.done() && corners < 4; ++corners) {
                const std::string corner = words.next();
                const size_t slash = corner.find('/');
                const long v = std::strtol(corner.c_str(), nullptr, 10);
                const long t = slash == std::string::npos ? 1 : std::strtol(corner.c_str() + slash + 1, nullptr, 10);
                ok = ok && v > 0 && t >= 0 && size_t(v) <= MOST_POINTS && size_t(t) <= MOST_POINTS;
                q.v[size_t(corners)] = uint16_t(v - 1);
                q.uv[size_t(corners)] = uint16_t(std::max(t, 1L) - 1);
            }
            ok = ok && corners >= 3;
            if (corners == 3) { q.v[3] = q.v[2]; q.uv[3] = q.uv[2]; }
            out->groups[group].push_back(q);
        }
    });
    if (out->uvs.empty()) out->uvs.push_back(Uv{ { 0, 0 } });
    for (const auto &g : out->groups)
        for (const Quad &q : g.second)
            for (int k = 0; k < 4; ++k) ok = ok && q.v[size_t(k)] < out->points.size() && q.uv[size_t(k)] < out->uvs.size();
    return ok && !out->points.empty() ? true : fail(why, "damaged mesh file");
}

bool build_pack(const Archive &core, const std::vector<const Archive *> &more, Pack *out, std::string *why) {
    Bytes text;
    ObjMesh mesh;
    if (!core.read("3dobjs/base.obj", &text, why) || !read_obj(text, &mesh, why)) return false;
    out->points.swap(mesh.points);
    out->uvs.swap(mesh.uvs);
    out->groups.swap(mesh.groups);
    if (!core.read("rigs/default_weights.mhw", &text, why) || !read_bones(text, out->points.size(), out, why)) return false;
    if (!add_shapes(core, out, why)) return false;
    for (const Archive *a : more) if (!add_shapes(*a, out, why)) return false;
    std::stable_sort(out->shapes.begin(), out->shapes.end(), [](const Shape &a, const Shape &b) { return a.name < b.name; });
    return true;
}

} // namespace daihuman

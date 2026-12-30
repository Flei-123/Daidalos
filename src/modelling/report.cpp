#include "asset.hpp"

#include "json_write.hpp"

namespace daimodel {

namespace {

size_t triangles_of(const std::vector<Surface> &surfaces) {
    size_t n = 0;
    for (const Surface &s : surfaces) n += s.mesh.triangle_count();
    return n;
}

template <class T, class Fn> std::string array_of(const std::vector<T> &items, Fn &&fn) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + fn(items[i]);
    return out + "]";
}

} // namespace

std::string report_json(const Model &model) {
    std::string out = "{\"name\":" + json_string(model.name);
    out += ",\"triangles\":" + std::to_string(triangles_of(model.surfaces));
    out += ",\"draw_calls\":" + std::to_string(model.surfaces.size());
    out += ",\"joints\":" + std::to_string(model.skeleton.joints.size());
    out += ",\"clips\":" + array_of(model.clips, [](const Clip &c) {
        return "{\"name\":" + json_string(c.name) + ",\"duration\":" + json_number(c.duration) +
               ",\"speed\":[" + json_number(c.speed_x) + "," + json_number(c.speed_z) + "]}";
    });
    out += ",\"lods\":" + array_of(model.lods, [](const Level &level) {
        return std::to_string(triangles_of(level.surfaces));
    });
    if (!model.origin.archives.empty()) out += ",\"sources\":" + array_of(model.origin.archives, json_string);
    if (!model.origin.notes.empty()) out += ",\"notes\":" + array_of(model.origin.notes, json_string);
    out += ",\"parts\":" + array_of(model.parts, [](const PartReport &p) {
        return "{\"name\":" + json_string(p.name) + ",\"high_triangles\":" + std::to_string(p.high_triangles) +
               (p.worn ? ",\"worn\":true}" : ",\"check\":" + to_json(p.check) + "}");
    });
    out += ",\"sharedPlanesSettled\":" + std::to_string(model.shared_planes);
    out += ",\"comesThrough\":" + array_of(model.through, [](const Through &t) {
        const int percent = static_cast<int>(t.share * 100 + 0.5);
        const std::string message = "part " + t.part + " comes through part " + t.layer + ", " +
                                    std::to_string(percent) + " % of its area";
        return "{\"part\":" + json_string(t.part) + ",\"through\":" + json_string(t.layer) +
               ",\"percent\":" + std::to_string(percent) + ",\"depth\":" + json_number(t.depth) +
               ",\"message\":" + json_string(message) + "}";
    });
    return out + "}";
}

} // namespace daimodel

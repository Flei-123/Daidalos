// nav.* - can one get there, and what does the walkable ground look like.
#include "../sim_input.hpp"

#include "dai_png.hpp"

#include <cmath>
#include <cstring>

namespace daiagent {
namespace {

// [x,y,z], or the name of a node: where that is right now.
bool point_of(const Args &args, const char *name, dai_vec3 *out) {
    if (args.vec3(name, out)) return true;
    const std::string node = args.str(name);
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    for (dai_node id : ids) {
        dai_node_desc r{};
        if (dai_doc_get(doc, id, &r) == DAI_OK && node == r.name) return daigame::live_transform(id, out, nullptr);
    }
    return false;
}

Result bad_point(const char *name) {
    return Result::fail(code::NOT_FOUND, std::string(name) + " is neither [x,y,z] nor the name of a node");
}

Json ground_report(dai_nav *nav) {
    dai_nav_stats s{};
    dai_nav_info(nav, &s);
    Json out = Json::object();
    out.set("cells", Json::array().push(s.columns_x).push(s.columns_z)).set("cellSize", s.cell_size)
       .set("points", s.nodes).set("blocked", s.blocked).set("buildMs", s.build_ms)
       .set("min", Json::array().push(s.bounds_min.x).push(s.bounds_min.z))
       .set("max", Json::array().push(s.bounds_max.x).push(s.bounds_max.z))
       .set("checksum", std::to_string(dai_nav_checksum(nav)));
    return out;
}

Result nav_info(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    return Result::success(ground_report(daigame::navigation()));
}

// The path between two points of the arguments, if both are given.
Result path_of(const Args &args, std::vector<dai_vec3> *points, Json *out) {
    dai_vec3 from{}, to{};
    if (!point_of(args, "from", &from)) return bad_point("from");
    if (!point_of(args, "to", &to)) return bad_point("to");
    const dai_nav_result found = daigame::find_path(from, to, points);
    float length = 0;
    dai_vec3 at = from;
    Json list = Json::array();
    for (const dai_vec3 &p : *points) {
        length += std::sqrt((p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z));
        at = p;
        list.push(Json::vec3(p));
    }
    out->set("result", found == DAI_NAV_COMPLETE ? "complete" : found == DAI_NAV_PARTIAL ? "partial" : "none")
        .set("length", length).set("points", list);
    points->insert(points->begin(), from);      // for drawing it
    return Result::success(Json::object());
}

Result nav_path(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    std::vector<dai_vec3> points;
    Json out = Json::object();
    result = path_of(args, &points, &out);
    return result.ok ? Result::success(out) : result;
}

Result nav_map(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    std::vector<dai_vec3> points;
    Json out = Json::object();
    if (args.has("from") || args.has("to")) {
        result = path_of(args, &points, &out);
        if (!result.ok) return result;
    }
    dai_nav *nav = daigame::navigation();
    dai_nav_stats s{};
    dai_nav_info(nav, &s);
    if (!s.columns_x) return Result::fail(code::NOT_FOUND, "the scene has no collision to walk on");
    std::vector<uint8_t> cells((size_t)s.columns_x * s.columns_z * 4);
    dai_nav_paint(nav, points.data(), (uint32_t)points.size(), cells.data());
    // Whole pixels per cell, large enough to look at.
    const uint32_t scale = std::max(1, std::min(args.integer("scale", 4), 16));
    const uint32_t width = s.columns_x * scale, height = s.columns_z * scale;
    std::vector<uint8_t> picture((size_t)width * height * 4);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x)
            std::memcpy(&picture[4 * ((size_t)y * width + x)],
                        &cells[4 * ((size_t)(y / scale) * s.columns_x + x / scale)], 4);
    const std::string file = args.str("out");
    if (!daiimg::write_png_rgb(file.c_str(), picture.data(), width, height))
        return Result::fail(code::IO, "cannot write " + file);
    out.set("out", file).set("width", width).set("height", height).set("ground", ground_report(nav));
    return Result::success(out);
}

void register_nav_commands() {
    add_command({ "nav.info", "The walkable ground of the running game: size, blocked points, bake time, checksum.",
                  session_params(), nav_info });
    add_command({ "nav.path", "Way on foot between two points: complete, or partial up to the nearest point.",
                  join_params(session_params(), {
                      { "from", ANY, true, "[x,y,z] or a node name" },
                      { "to", ANY, true, "[x,y,z] or a node name" } }),
                  nav_path });
    add_command({ "nav.map", "PNG of the walkable ground from above (+x right, +z down): grey by height, "
                             "red blocked, black none, a path in yellow.",
                  join_params(session_params(), {
                      { "out", STRING, true, "PNG file to write" },
                      { "from", ANY, false, "draw the path from here" },
                      { "to", ANY, false, "to here" },
                      { "scale", INTEGER, false, "pixels per cell (default 4)" } }),
                  nav_map, true });
}

DAI_COMMAND_MODULE(register_nav_commands)

}  // namespace
}  // namespace daiagent

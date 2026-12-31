// scene.check - faults one sees or walks through: covered writing, things in
// each other, missing or wrong hitboxes. See docs/SCENE_CHECK.md.
#include "../check/allow.hpp"
#include "../check/gather.hpp"
#include "../check/pictures.hpp"
#include "../check/rules.hpp"
#include "../sim_input.hpp"

#include "game.hpp"

#include <cmath>
#include <filesystem>
#include <map>

namespace daiagent {
namespace {

const int DEFAULT_TICKS = 90, MOST_TICKS = 36000, DEFAULT_PICTURES = 12, DEFAULT_LIMIT = 100;

Json rounded(const daicheck::V3 &v) {
    Json out = Json::array();
    for (double c : { v.x, v.y, v.z }) out.push(std::round(c * 100) / 100);
    return out;
}

Json finding_json(const daicheck::Finding &f) {
    Json out = Json::object();
    out.set("kind", f.kind).set("node", f.node);
    if (!f.other.empty()) out.set("other", f.other);
    out.set("at", rounded(f.place.centre())).set("size", rounded(f.place.size()))
       .set("depth", std::round(f.depth * 1000) / 1000).set("count", f.count).set("message", f.message);
    if (!f.picture.empty()) out.set("picture", f.picture);
    return out;
}

Result report(const daicheck::World &world, const std::vector<daicheck::Finding> &findings, int allowed, int limit) {
    std::map<std::string, int> kinds;
    Json list = Json::array();
    for (size_t i = 0; i < findings.size(); ++i) {
        ++kinds[findings[i].kind];
        if ((int)i < limit) list.push(finding_json(findings[i]));
    }
    Json counts = Json::object(), notes = Json::array();
    for (const auto &k : kinds) counts.set(k.first.c_str(), k.second);
    for (const std::string &n : world.notes) notes.push(n);
    Json out = Json::object();
    out.set("findings", list).set("total", (int)findings.size()).set("kinds", counts)
       .set("allowed", allowed).set("things", (int)world.things.size()).set("notes", notes);
    return Result::success(out);
}

Result scene_check(const Args &args) {
    const int ticks = args.integer("ticks", DEFAULT_TICKS);
    if (ticks < 0 || ticks > MOST_TICKS) return Result::fail(code::BAD_PARAM, "ticks must be 0..36000");
    Result result = ensure_session(args);
    if (!result.ok) return result;
    // Behaviours start their clips in the first ticks.
    for (int i = 0; i < ticks; ++i) daigame::step();
    daicheck::World world;
    daicheck::gather_world(session().ref.project, &world);
    std::vector<daicheck::Finding> findings = daicheck::run_rules(world);
    int allowed = 0;
    std::string error;
    if (!daicheck::apply_exceptions(session().ref.project, &findings, &allowed, &error))
        return Result::fail(code::BAD_PARAM, error);
    if (args.has("pictures")) {
        std::error_code ignored;  // photograph() reports a folder it cannot write to
        std::filesystem::create_directories(args.str("pictures"), ignored);
        if (!daicheck::photograph(world, &findings, args.str("pictures"), args.integer("most", DEFAULT_PICTURES), &error))
            return Result::fail(code::RENDER, error);
    }
    return report(world, findings, allowed, args.integer("limit", DEFAULT_LIMIT));
}

void register_scene_check_commands() {
    add_command({ "scene.check",
                  "Faults of a scene, worst first: covered writing, figures and things in each other, things one walks "
                  "through, hitboxes of the wrong size, tubes ending in a wall, stretched pictures (docs/SCENE_CHECK.md).",
                  join_params(session_params(), {
                      { "ticks", INTEGER, false, "ticks to run first, so figures take their pose (default 90)" },
                      { "pictures", STRING, false, "folder for one picture per finding" },
                      { "most", INTEGER, false, "how many findings get a picture (default 12)" },
                      { "limit", INTEGER, false, "how many findings are listed (default 100)" } }),
                  scene_check, true });
}

DAI_COMMAND_MODULE(register_scene_check_commands)

}  // namespace
}  // namespace daiagent

// sim.* and script.* - run the game and put code into it.
#include "../scene_file.hpp"
#include "../sim_input.hpp"

#include <cerrno>
#include <cstdio>
#include <sys/stat.h>

namespace daiagent {
namespace {

const int MAX_TICKS_PER_CALL = 36000;   // ten minutes at 60 Hz

Json sim_status() {
    Json out = Json::object();
    out.set("tick", current_tick()).set("errors", new_errors());
    return out;
}

Result sim_start(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    result = start_session(ref, (uint32_t)args.integer("seed", 1), 0, 0);
    if (!result.ok) return result;
    Json out = sim_status();
    out.set("scene", ref.scene).set("entities", dai_scene_count(daigame::scene()))
       .set("tick_hz", daigame::boot().tick_hz).set("physics", dai_backend_name(daigame::world()));
    if (!session().render_error.empty()) out.set("no_renderer", session().render_error);
    return Result::success(out);
}

Result sim_step(const Args &args) {
    const int ticks = args.integer("ticks", 1);
    if (ticks < 0 || ticks > MAX_TICKS_PER_CALL)
        return Result::fail(code::BAD_PARAM, "ticks must be 0.." + std::to_string(MAX_TICKS_PER_CALL));
    Result result = ensure_session(args);
    if (!result.ok) return result;
    InputPlan plan;
    result = plan.parse(args);
    if (!result.ok) return result;
    plan.run(0, ticks);
    plan.finish();
    return Result::success(sim_status());
}

Result sim_stop(const Args &) {
    stop_session();
    return Result();
}

Result script_eval(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    const std::string source = args.str("code");
    std::string json, error;
    if (!daigame::eval(source, &json, &error))
        return Result::fail(code::SCRIPT, error);
    session().recording.push_back(Recorded{ current_tick(), Recorded::EVAL, source });
    Json out = Json::object();
    out.set("value", Json::raw(json));
    return Result::success(out);
}

bool make_parent_dirs(const std::string &path) {
    for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1))
        if (mkdir(path.substr(0, at).c_str(), 0755) != 0 && errno != EEXIST) return false;
    return true;
}

Result attach_script(const Args &args, const std::string &script) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    dai_node node = DAI_INVALID_NODE;
    result = file.find(args.raw("attach"), &node);
    if (!result.ok) return result;
    dai_node_desc r{};
    dai_doc_get(file.doc(), node, &r);
    std::string field = r.script;
    if ((";" + field + ";").find(";" + script + ";") == std::string::npos)
        field += (field.empty() ? "" : ";") + script;
    if (field.size() >= sizeof(r.script)) return Result::fail(code::BAD_PARAM, "script list too long");
    std::snprintf(r.script, sizeof(r.script), "%s", field.c_str());
    dai_doc_set(file.doc(), node, &r);
    return file.save();
}

Result script_write(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    const std::string name = args.str("path");
    if (name.empty() || name[0] == '/' || name.find("..") != std::string::npos)
        return Result::fail(code::BAD_PARAM, "path is relative to assets/, without '..'");
    const std::string full = ref.project + "/assets/" + name;
    const std::string source = args.str("source");
    FILE *f = make_parent_dirs(full) ? std::fopen(full.c_str(), "wb") : nullptr;
    if (!f) return Result::fail(code::IO, "cannot write " + full);
    const bool written = std::fwrite(source.data(), 1, source.size(), f) == source.size();
    if (std::fclose(f) != 0 || !written) return Result::fail(code::IO, "short write on " + full);
    stop_session();                     // the running game holds the old code
    if (args.has("attach")) {
        result = attach_script(args, name);
        if (!result.ok) return result;
    }
    Json out = Json::object();
    out.set("path", "assets/" + name).set("bytes", source.size());
    return Result::success(out);
}

void register_sim_commands() {
    add_command({ "sim.start", "Loads the scene and runs every behaviour's init(). Deterministic.",
                  session_params(), sim_start, true });
    add_command({ "sim.step", "Advances exactly N physics ticks (starts the run if needed).",
                  join_params(join_params(session_params(),
                              { { "ticks", INTEGER, false, "number of ticks (default 1)" } }),
                              input_params()),
                  sim_step, true });
    add_command({ "sim.stop", "Ends the run.", {}, sim_stop, true });
    add_command({ "script.eval",
                  "Runs JavaScript in the running game (same API as behaviours); returns the value.",
                  join_params(session_params(), { { "code", STRING, true, "JavaScript source" } }),
                  script_eval, true });
    add_command({ "script.write", "Writes a behaviour file and optionally attaches it to a node.",
                  { { "project", STRING, false, "project directory" },
                    { "scene", STRING, false, "scene used by attach" },
                    { "path", STRING, true, "file under assets/, e.g. player.js" },
                    { "source", STRING, true, "file contents" },
                    { "attach", ANY, false, "node name or id that gets the behaviour" } },
                  script_write, true });
}

DAI_COMMAND_MODULE(register_sim_commands)

}  // namespace
}  // namespace daiagent

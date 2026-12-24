// sim.seek, state.save, state.load - go to any tick of a run and play on.
#include "../session.hpp"
#include "../text_file.hpp"

namespace daiagent {
namespace {

const uint64_t MAX_SEEK_TICK = 60ull * 60 * 60 * 4;     // four hours at 60 Hz

Json position() {
    Json out = Json::object();
    out.set("tick", current_tick()).set("checksum", daigame::state_checksum())
       .set("pending_inputs", daigame::pending_inputs()).set("goal", goal_json())
       .set("errors", new_errors());
    return out;
}

Result sim_seek(const Args &args) {
    if (!session().running) return Result::fail(code::NOT_FOUND, "no run to seek in: sim.start first");
    const double tick = args.num("tick", -1);
    if (tick < 0 || tick > (double)MAX_SEEK_TICK) return Result::fail(code::BAD_PARAM, "tick out of range");
    if ((uint64_t)tick < current_tick()) session().errors_reported = 0;
    std::string error;
    if (!daigame::seek((uint64_t)tick, &error)) return Result::fail(code::SCENE, error);
    return Result::success(position());
}

Result state_save(const Args &args) {
    if (!session().running) return Result::fail(code::NOT_FOUND, "no run to save: sim.start first");
    const std::string path = args.str("out");
    if (!write_text(path, daigame::save_state())) return Result::fail(code::IO, "cannot write " + path);
    Json out = Json::object();
    out.set("file", path).set("tick", current_tick()).set("checksum", daigame::state_checksum());
    return Result::success(out);
}

Result state_load(const Args &args) {
    const std::string path = args.str("file");
    std::string text, error;
    if (!read_text(path, &text)) return Result::fail(code::IO, "cannot read " + path);
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    result = start_session(ref, 1, 0, 0);
    if (!result.ok) return result;
    daigame::LoadReport report;
    if (!daigame::load_state(text, &report, &error)) return Result::fail(code::BAD_PARAM, path + ": " + error);
    session().errors_reported = 0;
    if (args.flag("verify", false) && !report.matches())
        return Result::fail(code::REPLAY_MISMATCH,
                            "checksum " + report.actual + " differs from saved " + report.expected);
    Json out = position();
    out.set("saved_tick", report.tick).set("match", report.matches());
    return Result::success(out);
}

void register_history_commands() {
    add_command({ "sim.seek", "Goes to a tick of the running game; backwards replays it from the start.",
                  { { "tick", INTEGER, true, "target tick" } }, sim_seek, true });
    add_command({ "state.save", "Writes the run up to now (seed, inputs, checksum) to a file.",
                  { { "out", STRING, true, "state file (JSON)" } }, state_save, true });
    add_command({ "state.load", "Rebuilds a saved run and goes on from there, also after a code change.",
                  { { "file", STRING, true, "state file" },
                    { "project", STRING, false, "project directory" },
                    { "verify", BOOLEAN, false, "fail when the checksum differs from the saved one" } },
                  state_load, true });
}

DAI_COMMAND_MODULE(register_history_commands)

}  // namespace
}  // namespace daiagent

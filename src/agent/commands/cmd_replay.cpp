// replay.* - store what a run was fed and prove that it happens again.
#include "../scene_file.hpp"
#include "../sim_input.hpp"
#include "../text_file.hpp"

#include <cstring>

namespace daiagent {
namespace {

const char *kind_name(Recorded::Kind kind) {
    if (kind == Recorded::KEY) return "key";
    if (kind == Recorded::MOUSE) return "mouse";
    return "eval";
}

Json recorded_json(const Recorded &r) {
    Json out = Json::object();
    out.set("tick", r.tick).set("kind", kind_name(r.kind));
    if (r.kind == Recorded::KEY) out.set("key", r.text).set("down", r.down);
    if (r.kind == Recorded::EVAL) out.set("code", r.text);
    if (r.kind == Recorded::MOUSE) out.set("dx", r.dx).set("dy", r.dy).set("buttons", r.buttons);
    return out;
}

Recorded recorded_from(const daijson::Value *v) {
    Recorded r{ (uint64_t)v->num_at("tick", 0), Recorded::KEY, v->str_at("key") };
    const std::string kind = v->str_at("kind");
    const daijson::Value *down = v->get("down");
    r.down = down && down->boolean;
    if (kind == "eval") { r.kind = Recorded::EVAL; r.text = v->str_at("code"); }
    if (kind == "mouse") {
        r.kind = Recorded::MOUSE;
        r.dx = v->num_at("dx", 0);
        r.dy = v->num_at("dy", 0);
        r.buttons = v->int_at("buttons", 0);
    }
    return r;
}

Result replay_save(const Args &args) {
    if (!session().running) return Result::fail(code::NOT_FOUND, "no run to save: sim.start first");
    Json events = Json::array();
    for (const Recorded &r : session().recording) events.push(recorded_json(r));
    Json replay = Json::object();
    const std::string checksum = state_checksum();
    replay.set("version", 1).set("scene", session().ref.scene).set("seed", session().seed)
          .set("ticks", current_tick()).set("checksum", checksum).set("events", events);
    const std::string out_path = args.str("out");
    if (!write_text(out_path, replay.dump() + "\n"))
        return Result::fail(code::IO, "cannot write " + out_path);
    Json out = Json::object();
    out.set("file", out_path).set("ticks", current_tick()).set("checksum", checksum);
    return Result::success(out);
}

// Applies every event due at the current tick.
size_t apply_due(const std::vector<Recorded> &events, size_t next) {
    while (next < events.size() && events[next].tick <= current_tick()) apply(events[next++]);
    return next;
}

Result replay_run(const Args &args) {
    const std::string path = args.str("file");
    std::string text, error;
    if (!read_text(path, &text)) return Result::fail(code::IO, "cannot read " + path);
    daijson::Document doc;
    if (!doc.parse(text.data(), text.size(), &error) || !doc.root()->get("events"))
        return Result::fail(code::BAD_PARAM, path + " is not a replay");
    const daijson::Value *root = doc.root();
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    ref.scene = root->str_at("scene");
    result = start_session(ref, (uint32_t)root->num_at("seed", 1), 0, 0);
    if (!result.ok) return result;
    std::vector<Recorded> events;
    for (const daijson::Value *v : root->get("events")->items) events.push_back(recorded_from(v));
    const uint64_t ticks = (uint64_t)root->num_at("ticks", 0);
    size_t next = 0;
    while (current_tick() < ticks) {
        next = apply_due(events, next);
        daigame::step();
    }
    apply_due(events, next);
    const std::string expected = root->str_at("checksum"), actual = state_checksum();
    if (expected != actual)
        return Result::fail(code::REPLAY_MISMATCH,
                            "checksum " + actual + " differs from recorded " + expected);
    Json out = Json::object();
    out.set("match", true).set("ticks", ticks).set("checksum", actual).set("errors", new_errors());
    return Result::success(out);
}

void register_replay_commands() {
    add_command({ "replay.save", "Writes the inputs of the current run and its end checksum.",
                  { { "out", STRING, true, "replay file (JSON)" } }, replay_save, true });
    add_command({ "replay.run", "Runs a saved replay again and compares the checksum.",
                  { { "file", STRING, true, "replay file" },
                    { "project", STRING, false, "project directory" } },
                  replay_run, true });
}

DAI_COMMAND_MODULE(register_replay_commands)

}  // namespace
}  // namespace daiagent

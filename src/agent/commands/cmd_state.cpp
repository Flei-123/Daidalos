// state.* - what is where, what touched what, what went wrong.
#include "../scene_file.hpp"
#include "../sim_input.hpp"

#include <cstring>

namespace daiagent {
namespace {

bool wanted(const Args &args, const dai_node_desc &r) {
    const daijson::Value *names = args.raw("nodes");
    // Without a list: what can move by itself.
    if (!names) return (!r.no_body && r.motion != DAI_STATIC) || r.script[0];
    for (const daijson::Value *n : names->items)
        if (std::strcmp(n->string(), r.name) == 0) return true;
    return false;
}

// What a driver would want to know: how fast, which gear, what the tyres do.
Json vehicle_report(dai_vehicle vehicle) {
    Json out = Json::object();
    dai_vehicle_state state{};
    if (dai_vehicle_get_state(daigame::world(), vehicle, &state) != DAI_OK) return out;
    Json wheels = Json::array();
    for (uint32_t i = 0; i < state.wheel_count; ++i) {
        dai_wheel_state wheel{};
        if (dai_vehicle_get_wheel(daigame::world(), vehicle, i, &wheel) != DAI_OK) continue;
        Json item = Json::object();
        item.set("contact", wheel.contact != 0).set("sliding", wheel.sliding != 0).set("load", wheel.load);
        wheels.push(item);
    }
    out.set("speed", state.speed).set("rpm", state.engine_rpm).set("gear", state.gear).set("wheels", wheels);
    return out;
}

Json live_node(dai_node node, const dai_node_desc &r, bool detail) {
    Json item = Json::object();
    item.set("id", (unsigned)node).set("name", r.name);
    dai_vec3 pos{};
    dai_quat rot{ 0, 0, 0, 1 };
    daigame::live_transform(node, &pos, &rot);
    item.set("pos", Json::vec3(pos));
    if (r.vehicle) {
        const dai_vehicle vehicle = dai_doc_sync_vehicle(daigame::doc_sync(), node);
        item.set("vehicle", vehicle != DAI_INVALID_VEHICLE
                     ? vehicle_report(vehicle)
                     : Json::object().set("error", "not built: needs a dynamic rigidbody and wheel children"));
    }
    if (!detail) return item;
    Json q = Json::array();
    q.push(rot.x).push(rot.y).push(rot.z).push(rot.w);
    item.set("quat", q);
    const dai_entity e = dai_doc_sync_entity(daigame::doc_sync(), node);
    const dai_body body = e ? dai_scene_body(daigame::scene(), e) : 0;
    dai_vec3 linear{}, angular{};
    if (body && dai_body_get_velocity(daigame::world(), body, &linear, &angular) == DAI_OK)
        item.set("vel", Json::vec3(linear));
    const std::vector<dai_vec3> walkers = daigame::swarm_walkers(node);
    if (!walkers.empty()) {
        Json places = Json::array();
        for (const dai_vec3 &p : walkers) places.push(Json::vec3(p));
        item.set("walkers", places);
    }
    return item;
}

Result state_query(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    const bool detail = args.flag("detail", false);
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    Json nodes = Json::array();
    for (dai_node id : ids) {
        dai_node_desc r{};
        if (dai_doc_get(doc, id, &r) == DAI_OK && wanted(args, r)) nodes.push(live_node(id, r, detail));
    }
    Json out = Json::object();
    out.set("tick", current_tick()).set("checksum", daigame::state_checksum()).set("nodes", nodes);
    return Result::success(out);
}

Result state_events(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    const std::string kind = args.str("kind");
    const uint64_t since = (uint64_t)args.num("since", 0);
    const size_t limit = (size_t)args.integer("limit", 50);
    std::vector<const daigame::Event *> matching;
    for (const daigame::Event &e : daigame::events())
        if (e.tick >= since && (kind.empty() || e.kind == kind)) matching.push_back(&e);
    Json list = Json::array();
    for (size_t i = matching.size() > limit ? matching.size() - limit : 0; i < matching.size(); ++i) {
        const daigame::Event &e = *matching[i];
        Json item = Json::object();
        item.set("tick", e.tick).set("kind", e.kind).set("a", e.a);
        if (!e.b.empty()) item.set("b", e.b);
        item.set("value", e.value);
        list.push(item);
    }
    Json out = Json::object();
    out.set("total", matching.size()).set("events", list);    // the newest `limit`
    return Result::success(out);
}

Result state_errors(const Args &args) {
    Result result = ensure_session(args);
    if (!result.ok) return result;
    session().errors_reported = 0;          // all of them, not only the new ones
    Json out = Json::object();
    out.set("errors", new_errors());
    return Result::success(out);
}

void register_state_commands() {
    add_command({ "state.query", "Positions in the running game, with a state checksum. "
                                 "Vehicle nodes also report speed, rpm, gear and each wheel.",
                  join_params(session_params(), {
                      { "nodes", ARRAY, false, "node names (default: moving and scripted nodes)" },
                      { "detail", BOOLEAN, false, "rotation and velocity too" } }),
                  state_query });
    add_command({ "state.events", "Contacts, sounds, progress, wins and losses of the run (newest last).",
                  join_params(session_params(), {
                      { "kind", STRING, false, "contact, touch, audio, music, progress, win or lose" },
                      { "since", INTEGER, false, "from this tick on" },
                      { "limit", INTEGER, false, "at most this many (default 50)" } }),
                  state_events });
    add_command({ "state.errors", "Script errors of the run with file and line, and models that could not be shown.",
                  session_params(), state_errors });
}

DAI_COMMAND_MODULE(register_state_commands)

}  // namespace
}  // namespace daiagent

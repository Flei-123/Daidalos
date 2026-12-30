// The running game's co-op room: the net.* calls behind kit.net (docs/NETWORK.md).
#include "game_net.hpp"

#include "game_state.hpp"
#include "net/session.hpp"
#include "script_calls.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

// Outlives scene changes, so it is not part of State; stop() closes it.
std::unique_ptr<dainet::Session> g_session;
std::vector<dai_node> g_players;        // nodes that are players: no wall to each other

const int POSE_VALUES = 7;
enum RoomState { OFF, SEARCHING, HOSTING, JOINED, FAILED };

// A replay has no line: whatever came over it is not part of the recorded inputs.
dainet::Session *session() { return state().run.replaying ? nullptr : g_session.get(); }

uint32_t node_id(double node) { return dainet::name_id(node_name((dai_node)node)); }

bool read_pose(const CallArgs &args, int first, dainet::Pose *out) {
    if (args.count < first + POSE_VALUES) return false;
    for (int i = 0; i < 3; ++i) out->pos[i] = (float)args.at(first + i);
    for (int i = 0; i < 4; ++i) out->rot[i] = (float)args.at(first + 3 + i);
    return true;
}

void answer_pose(const dainet::Pose &pose, std::vector<double> *out) {
    out->insert(out->end(), pose.pos, pose.pos + 3);
    out->insert(out->end(), pose.rot, pose.rot + 4);
}

void remember_player(dai_node node) {
    if (std::find(g_players.begin(), g_players.end(), node) == g_players.end()) g_players.push_back(node);
}

bool move_is_clear(int, const float from[3], const float to[3]) {
    return clear_line(dai_vec3{ from[0], from[1], from[2] }, dai_vec3{ to[0], to[1], to[2] }, g_players);
}

// Values: delay, jitter (seconds), loss (0..1), seed, port, interpolation delay.
dainet::Config config_of(const CallArgs &args) {
    dainet::Config config;
    const std::string text = args.text ? args.text : "";
    const size_t at = text.find('@');
    config.code = text.substr(0, at);
    if (at != std::string::npos) config.address = text.substr(at + 1);
    config.line.delay = std::max(0.0, args.at(0));
    config.line.jitter = std::max(0.0, args.at(1));
    config.line.loss = std::max(0.0, args.at(2));
    config.line.seed = (uint32_t)args.at(3);
    if (args.at(4) > 0 && args.at(4) < 65536) config.port = (uint16_t)args.at(4);
    if (args.count > 5 && args.at(5) >= 0 && args.at(5) <= 1) config.delay = args.at(5);
    return config;
}

double open_room(const CallArgs &args, bool hosting) {
    if (state().run.replaying) return 0;
    close_net();
    std::string error;
    const dainet::Config config = config_of(args);
    g_session = hosting ? dainet::Session::host(config, &error) : dainet::Session::join(config, &error);
    if (!g_session) {
        log("net: %s", error.c_str());
        return 0;
    }
    g_session->move_allowed = move_is_clear;
    return 1;
}

double host_room(const CallArgs &args) { return open_room(args, true); }
double join_room(const CallArgs &args) { return open_room(args, false); }
double leave_room(const CallArgs &) { close_net(); return 1; }

double room_state(const CallArgs &) {
    if (!session()) return OFF;
    switch (session()->state()) {
    case dainet::State::SEARCHING: return SEARCHING;
    case dainet::State::HOSTING: return HOSTING;
    case dainet::State::JOINED: return JOINED;
    default: return FAILED;
    }
}

double own_slot(const CallArgs &) { return session() ? session()->slot() : 0; }
double player_bits(const CallArgs &) { return session() ? session()->players() : 0; }
double room_clock(const CallArgs &) { return session() ? session()->clock() : 0; }
double room_port(const CallArgs &) { return session() ? session()->port() : 0; }
double shown_time(const CallArgs &args) { return session() ? session()->remote_time((int)args.at(0)) : 0; }

double request_use(const CallArgs &args) {
    if (session()) session()->request_use(node_id(args.at(0)));
    return 0;
}

// node, range: did a guest use it from within reach?
double take_use(const CallArgs &args) {
    int slot = 0;
    if (!session() || !session()->take_use(node_id(args.at(0)), &slot)) return 0;
    dainet::Pose guest;
    dai_vec3 thing{};
    if (!session()->remote_pose(slot, &guest) || !live_transform((dai_node)args.at(0), &thing, nullptr)) return 0;
    const float dx = guest.pos[0] - thing.x, dy = guest.pos[1] - thing.y, dz = guest.pos[2] - thing.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz) <= (float)args.at(1) ? 1 : 0;
}

double set_value(const CallArgs &args) {
    if (session()) session()->set_value(dainet::name_id(args.text ? args.text : ""), args.at(0));
    return 0;
}

void get_value(const CallArgs &args, std::vector<double> *out) {
    double value = 0;
    if (session() && session()->value(dainet::name_id(args.text ? args.text : ""), &value)) out->push_back(value);
}

void room_code(const CallArgs &, std::vector<double> *out) {
    if (!session()) return;
    for (char c : session()->code()) out->push_back(c);
}

// node, pose: publishes the own player; answers where the host puts it back.
void local_player(const CallArgs &args, std::vector<double> *out) {
    dainet::Pose pose;
    if (!session() || !read_pose(args, 1, &pose)) return;
    remember_player((dai_node)args.at(0));
    dainet::Pose correction;
    if (session()->take_correction(&correction)) answer_pose(correction, out);
    else session()->set_local_pose(pose);
}

// node, slot, pose: answers how the other player of that slot looks now.
void other_player(const CallArgs &args, std::vector<double> *out) {
    dainet::Pose pose;
    if (!session() || !read_pose(args, 2, &pose)) return;
    remember_player((dai_node)args.at(0));
    const int slot = (int)args.at(1);
    session()->set_spawn(slot, pose);       // counts until its first move
    dainet::Pose seen;
    if (session()->remote_pose(slot, &seen)) answer_pose(seen, out);
}

// node, pose: the host publishes it, a guest is told where it is.
void synced_thing(const CallArgs &args, std::vector<double> *out) {
    dainet::Pose pose;
    if (!session() || !read_pose(args, 1, &pose)) return;
    const uint32_t id = node_id(args.at(0));
    session()->publish_thing(id, pose);
    dainet::Pose seen;
    if (session()->thing_pose(id, &seen)) answer_pose(seen, out);
}

const NumberCall NUMBERS[] = {
    { "net.host", host_room },      { "net.join", join_room },      { "net.leave", leave_room },
    { "net.state", room_state },    { "net.slot", own_slot },       { "net.players", player_bits },
    { "net.clock", room_clock },    { "net.port", room_port },      { "net.shown", shown_time },
    { "net.request", request_use }, { "net.take", take_use },       { "net.set", set_value },
};

const ListCall LISTS[] = {
    { "net.code", room_code },      { "net.player", local_player }, { "net.avatar", other_player },
    { "net.sync", synced_thing },   { "net.get", get_value },
};

}  // namespace

NetTick::NetTick() {
    if (session()) session()->receive(tick_seconds());
}

NetTick::~NetTick() {
    if (session()) session()->send();
}

void close_net() {
    g_session.reset();
    g_players.clear();
}

CallTable net_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame

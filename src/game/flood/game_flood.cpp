// Reads rooms, openings and pumps out of the document, runs a tick of the water
// between them and answers where water is.
#include "game_flood.hpp"

#include "flood_model.hpp"
#include "../game_state.hpp"
#include "../power/game_power.hpp"
#include "../staging.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace daigame {
namespace {

const float SHUT = 0.02f;           // an opening this little open is shut and tight
const float WET = 0.005f;           // metres; thinner than this is a puddle nobody swims in

bool is_room(const dai_node_desc &r) {
    return r.room_size.x > 0 && r.room_size.y > 0 && r.room_size.z > 0 && !r.disabled;
}

struct Scene {
    std::vector<daiflood::Room> rooms;
    std::vector<daiflood::Opening> openings;
    std::vector<daiflood::Pump> pumps;
    std::vector<dai_node> room_nodes, opening_nodes;
    std::map<std::string, int> names;

    // An empty name is the open water or the drain. A named room that is not there
    // (its part is not loaded) answers false, so nothing runs through meanwhile.
    bool find_room(const char *name, int *index) const {
        *index = daiflood::OUTSIDE;
        if (!name[0]) return true;
        const auto found = names.find(name);
        if (found == names.end()) return false;
        *index = found->second;
        return true;
    }
};

// Moves the boxes to where their nodes are now and gives new rooms their water.
void place_rooms(Scene *scene) {
    State &g = state();
    FloodRun &run = g.run.flood;
    run.rooms.clear();
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        dai_vec3 at{};
        if (!r || !is_room(*r) || !live_transform(n, &at, nullptr)) continue;
        const dai_vec3 s = r->room_size;
        daiflood::Room room;
        room.floor = at.y - s.y * 0.5f;
        room.height = s.y;
        room.area = (double)s.x * s.z;
        const auto kept = run.volume.find(n);
        room.volume = kept != run.volume.end()
                          ? kept->second
                          : room.area * std::min(std::max(r->room_water, 0.0f), s.y);
        run.volume[n] = room.volume;
        RoomNow now;
        now.node = n;
        now.lo = { at.x - s.x * 0.5f, at.y - s.y * 0.5f, at.z - s.z * 0.5f };
        now.hi = { at.x + s.x * 0.5f, at.y + s.y * 0.5f, at.z + s.z * 0.5f };
        now.level = (float)room.level();
        now.wet = room.volume > room.area * WET;
        run.rooms.push_back(now);
        if (!scene) continue;
        scene->names[r->name] = (int)scene->rooms.size();
        scene->rooms.push_back(room);
        scene->room_nodes.push_back(n);
    }
}

void read_opening(Scene *scene, dai_node n, const dai_node_desc &r) {
    dai_vec3 at{};
    if (!live_transform(n, &at, nullptr)) return;
    daiflood::Opening o;
    if (!scene->find_room(r.opening_a, &o.a) || !scene->find_room(r.opening_b, &o.b)) return;
    o.width = r.opening_size.x;
    o.height = r.opening_size.y;
    o.sill = at.y - r.opening_size.y * 0.5f;
    o.open = r.opening_open > SHUT ? r.opening_open : 0;
    float sea = 0;
    o.has_sea = water_height(at.x, at.z, &sea);
    o.sea = sea;
    scene->openings.push_back(o);
    scene->opening_nodes.push_back(n);
}

void read_pipes(Scene *scene) {
    State &g = state();
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        if (!r || r->disabled) continue;
        if (r->opening_a[0]) read_opening(scene, n, *r);
        int from = 0, to = 0;
        if (r->pump_from[0] && r->pump_rate > 0 && node_powered(n) && scene->find_room(r->pump_from, &from) &&
            scene->find_room(r->pump_to, &to))
            scene->pumps.push_back({ from, to, r->pump_rate });
    }
}

void keep_openings(const Scene &scene) {
    State &g = state();
    FloodRun &run = g.run.flood;
    run.openings.clear();
    for (size_t i = 0; i < scene.openings.size(); ++i) {
        const dai_node_desc *r = dai_doc_peek(g.doc, scene.opening_nodes[i]);
        OpeningNow now;
        now.flow = (float)scene.openings[i].flow;
        now.load = (float)daiflood::load(scene.rooms, scene.openings[i]);
        now.held = r && scene.openings[i].open <= 0 && now.load > r->opening_holds;
        run.openings[scene.opening_nodes[i]] = now;
    }
}

}  // namespace

void update_flood(double dt) {
    State &g = state();
    Scene scene;
    place_rooms(&scene);
    read_pipes(&scene);
    if (scene.rooms.empty()) { g.run.flood.openings.clear(); return; }
    daiflood::step(&scene.rooms, &scene.openings, scene.pumps, dt);
    for (size_t i = 0; i < scene.rooms.size(); ++i) {
        g.run.flood.volume[scene.room_nodes[i]] = scene.rooms[i].volume;
        g.run.flood.rooms[i].level = (float)scene.rooms[i].level();
        g.run.flood.rooms[i].wet = scene.rooms[i].volume > scene.rooms[i].area * WET;
    }
    keep_openings(scene);
}

void refresh_rooms() { place_rooms(nullptr); }

const RoomNow *room_at(dai_vec3 p) {
    const RoomNow *smallest = nullptr;
    float size = 0;
    for (const RoomNow &room : state().run.flood.rooms) {
        if (p.x < room.lo.x || p.x > room.hi.x || p.y < room.lo.y || p.y > room.hi.y ||
            p.z < room.lo.z || p.z > room.hi.z) continue;
        const float volume = (room.hi.x - room.lo.x) * (room.hi.y - room.lo.y) * (room.hi.z - room.lo.z);
        if (smallest && volume >= size) continue;       // a cabin inside a flooded shaft wins
        smallest = &room;
        size = volume;
    }
    return smallest;
}

bool water_surface_at(dai_vec3 place, float *y) {
    if (const RoomNow *room = room_at(place)) {
        *y = room->level;
        return room->wet;
    }
    return water_height(place.x, place.z, y);
}

bool water_depth_at(dai_vec3 place, float *depth) {
    float surface = 0;
    if (!water_surface_at(place, &surface)) return false;
    *depth = surface - place.y;
    return true;
}

void set_room_water(dai_node room, float metres) {
    const dai_node_desc *r = dai_doc_peek(state().doc, room);
    if (!r || !is_room(*r)) return;
    const float depth = std::min(std::max(metres, 0.0f), r->room_size.y);
    state().run.flood.volume[room] = (double)r->room_size.x * r->room_size.z * depth;
    place_rooms(nullptr);
}

float room_water(dai_node room) {
    for (const RoomNow &r : state().run.flood.rooms)
        if (r.node == room) return r.wet ? r.level - r.lo.y : 0;
    return 0;
}

void flood_digest(uint64_t *hash) {
    for (const auto &room : state().run.flood.volume) {
        // millilitres: the last bits of a double are not what a run is about
        const long long water = std::llround(room.second * 1e6);
        const unsigned char *bytes = (const unsigned char *)&water;
        for (size_t i = 0; i < sizeof(water); ++i) { *hash ^= bytes[i]; *hash *= 1099511628211ull; }
    }
}

}  // namespace daigame

// The native half of kit.decal and kit.wipe (include/kit/decals.inl).
#include "decals.hpp"

#include "../game_state.hpp"
#include "../script_calls.hpp"

namespace daigame {
namespace {

enum { AT, NORMAL = 3, SIZE = 6, COLOR = 9, TURN = 12, OPACITY, LIFE, FADE, ON };

dai_vec3 vec3_at(const CallArgs &a, int first) {
    return { (float)a.at(first), (float)a.at(first + 1), (float)a.at(first + 2) };
}

double lay(const CallArgs &a) {
    LaidDecal d;
    d.material = a.text;
    d.position = vec3_at(a, AT);
    d.rotation = decal_rotation(vec3_at(a, NORMAL), (float)a.at(TURN));
    const dai_vec3 size = vec3_at(a, SIZE);
    d.half_extent = { size.x * 0.5f, size.y * 0.5f, size.z * 0.5f };
    d.color = vec3_at(a, COLOR);
    d.opacity = (float)a.at(OPACITY);
    d.life = a.at(LIFE);
    d.fade = a.at(FADE);
    if (a.at(ON) > 0) d.on = (dai_node)(uint32_t)a.at(ON);
    return lay_decal(d);
}

double wipe(const CallArgs &a) { return wipe_decal((uint32_t)a.at(0), a.at(1)) ? 1 : 0; }
double count(const CallArgs &) { return (double)state().run.decals.all.size(); }

const NumberCall CALLS[] = { { "decal", lay }, { "decal.wipe", wipe }, { "decal.count", count } };

}  // namespace

CallTable decal_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame

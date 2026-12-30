// The sound of a touch: event "touch_<matter>_<kind>" of the project's bank
// (`dai touch.sounds` makes them from recordings). A bank without it stays silent.
#include "touch.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float DRAG_LOUDNESS = 0.6f;       // of a hit: sliding and rolling go on and on
const float STEP_LOUDNESS = 0.7f;       // of its recording, whatever the strength

const size_t MAX_HEARD = 4096;          // the film takes them every tick; a long game keeps the first

std::string name_of(dai_node node) { return node ? node_name(node) : "world"; }

// Heavier is lower; a little scatter from the place, so repeats differ without dice.
float pitch_of(const Touch &t) {
    const float scatter = std::sin(t.point.x * 12.9898f + t.point.z * 78.233f);
    return 1.12f - 0.24f * std::min(1.0f, t.impulse / 200.0f) + 0.06f * scatter;
}

}  // namespace

void sound_at(const Heard &h) {
    const double at[3] = { h.point.x, h.point.y, h.point.z };
    play_at(h.event.c_str(), at, h.volume, h.pitch);
    if (state().heard.size() < MAX_HEARD) state().heard.push_back(h);
}

void sound_touches(const std::vector<Touch> &touches) {
    State &g = state();
    for (const Touch &t : touches) {
        if (t.sound <= 0) continue;
        Heard h;
        h.tick = run_tick();
        h.event = std::string("touch_") + matter_name(t.matter) + "_" + touch_kind_name(t.kind);
        h.volume = t.sound * (t.kind == TouchKind::STEP ? STEP_LOUDNESS
                              : (0.2f + 0.8f * t.strength) * (t.kind == TouchKind::HIT ? 1.0f : DRAG_LOUDNESS));
        h.pitch = pitch_of(t);
        h.point = t.point;
        sound_at(h);
        if (g.options.record_events)
            g.events.push_back(Event{ h.tick, "touch", h.event, name_of(t.a) + "|" + name_of(t.b), t.strength });
    }
}

std::vector<Heard> take_heard() {
    std::vector<Heard> out;
    out.swap(state().heard);
    return out;
}

}  // namespace daigame

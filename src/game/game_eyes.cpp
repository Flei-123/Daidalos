// The brightness at the eyes is worked out from the scene, not read back from a
// picture: every machine and every replay has to arrive at the same exposure.
#include "game_state.hpp"
#include "script_calls.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const int64_t RESCAN_TICKS = 30;
// Light at the eyes that needs no correction, and how far it may go either way.
const float NORMAL_LIGHT = 0.25f, FAINTEST = 0.01f;
const float LEAST_GAIN = 0.6f, MOST_GAIN = 3.0f;

void rescan(EyesRun *eyes) {
    eyes->lamps.clear();
    for (dai_node n : all_nodes(state().doc)) {
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (record && record->light) eyes->lamps.push_back(n);
    }
}

int where(void *, dai_node node, dai_vec3 *pos, dai_quat *rot) { return live_transform(node, pos, rot); }

// What a lamp puts on something at `at` that faces it, walls not counted.
float reaching(const dai_light &l, const dai_vec3 &at) {
    const float dx = at.x - l.position.x, dy = at.y - l.position.y, dz = at.z - l.position.z;
    const float away = std::sqrt(dx * dx + dy * dy + dz * dz), x = away / l.range;
    if (x >= 1) return 0;
    const float window = 1 - x * x * x * x;
    float cone = 1;
    if (l.type == DAI_LIGHT_SPOT && away > 1e-3f) {
        const float along = (dx * l.direction.x + dy * l.direction.y + dz * l.direction.z) / away;
        const float outer = std::cos(l.outer_deg * 3.14159265f / 180);
        cone = along > outer ? 1.0f : 0.0f;
    }
    const float bright = l.intensity * std::max({ l.color.x, l.color.y, l.color.z });
    return bright * cone * window * window / std::max(away * away, 1.0f);
}

float light_at(const EyesRun &eyes, const dai_vec3 &at) {
    std::vector<dai_light> lamps;
    std::vector<dai_node> owners;
    dai_host_sun sun;
    dai_lights_host_read(state().doc, where, nullptr, &eyes.lamps, &lamps, &sun, nullptr, &owners);
    power_lamps(&lamps, &owners);
    const dai_environment &env = state().lights.shown.environment;
    float light = env.ambient * (env.sky.x + env.sky.y + env.sky.z) / 3 * 0.25f;
    for (const dai_light &l : lamps) light += reaching(l, at);
    return light;
}

double eyes_call(const CallArgs &a) {
    EyesRun &eyes = state().run.eyes;
    eyes.node = (dai_node)(uint32_t)a.at(0);
    eyes.strength = (float)a.at(1);
    eyes.dark_seconds = (float)a.at(2);
    eyes.bright_seconds = (float)a.at(3);
    eyes.in_films = a.at(4) != 0;
    return eyes.gain;
}

const NumberCall CALLS[] = { { "eyes", eyes_call } };

}  // namespace

void update_eyes() {
    EyesRun &eyes = state().run.eyes;
    if (eyes.node == DAI_INVALID_NODE || eyes.strength <= 0 || !dai_doc_valid(state().doc, eyes.node)) {
        eyes.gain = 1;
        eyes.settled = false;
        return;
    }
    const int64_t now = (int64_t)run_tick();
    if (eyes.scanned < 0 || now - eyes.scanned >= RESCAN_TICKS) {
        rescan(&eyes);
        eyes.scanned = now;
    }
    dai_vec3 at{};
    dai_quat turned{ 0, 0, 0, 1 };
    live_transform(eyes.node, &at, &turned);
    const float seen = std::sqrt(NORMAL_LIGHT / std::max(light_at(eyes, at), FAINTEST));
    const float wanted = 1 + (std::min(std::max(seen, LEAST_GAIN), MOST_GAIN) - 1) * std::min(eyes.strength, 1.0f);
    const float seconds = wanted > eyes.gain ? eyes.dark_seconds : eyes.bright_seconds;
    const float step = seconds > 0 ? 1 - std::exp(-(float)tick_seconds() / seconds) : 1.0f;
    eyes.gain = eyes.settled ? eyes.gain + (wanted - eyes.gain) * step : wanted;
    eyes.settled = true;
}

float eyes_gain() {
    const EyesRun &eyes = state().run.eyes;
    return state().filming && !eyes.in_films ? 1.0f : eyes.gain;
}

void eyes_digest(uint64_t *hash) {
    uint32_t bits;
    std::memcpy(&bits, &state().run.eyes.gain, sizeof(bits));
    *hash = (*hash ^ bits) * 1099511628211ull;
}

CallTable eyes_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame

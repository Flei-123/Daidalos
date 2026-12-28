// kit.cutscene (include/kit/cutscene.inl).
#include "game_state.hpp"
#include "script_calls.hpp"

#include "../film/live/playback.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

CutsceneRun &cut() { return state().run.cutscene; }

double play(const CallArgs &a) {
    std::string error;
    if (play_cutscene(a.text, &error)) return 1;
    log("cutscene %s: %s", a.text, error.c_str());
    return 0;
}

// text: the key that skips when held, "" = it cannot be skipped. 0: its seconds.
double skip(const CallArgs &a) {
    cut().skip_key = a.text;
    cut().skip_hold = std::max(0.0, a.at(0));
    return 0;
}

double stop(const CallArgs &) {
    stop_cutscene();
    return 0;
}

// playing, done, seconds, length, shot, how far the skip key is held, skipping
void status(const CallArgs &, std::vector<double> *out) {
    const CutsceneRun &run = cut();
    const bool playing = run.playback != nullptr;
    const double hold = run.skip_hold / tick_seconds();
    *out = { playing ? 1.0 : 0.0,
             run.done ? 1.0 : 0.0,
             playing ? cutscene_time() : 0,
             playing ? run.playback->duration() : 0,
             playing ? (double)run.playback->shot_index() : -1,
             playing && hold > 0 ? std::min(1.0, run.held / hold) : 0,
             cutscene_hurry() ? 1.0 : 0.0 };
}

// eye, look, fov and roll of the picture now, sequence or not
void view(const CallArgs &, std::vector<double> *out) {
    const Camera c = game_camera();
    *out = { c.eye.x, c.eye.y, c.eye.z, c.look.x, c.look.y, c.look.z, c.fov, c.roll };
}

// Pairs of (0 = title, 1 = sound; index) that start now.
void due(const CallArgs &, std::vector<double> *out) {
    if (!cut().playback) return;
    for (int i : cut().playback->due_titles(cutscene_time())) out->insert(out->end(), { 0.0, (double)i });
    for (int i : cut().playback->due_sounds(cutscene_time())) out->insert(out->end(), { 1.0, (double)i });
}

// Lists carry numbers only: a text travels as one number per byte (UTF-8).
void append_bytes(const std::string &text, std::vector<double> *out) {
    for (unsigned char c : text) out->push_back(c);
}

// 0: kind, 1: index. A title answers its seconds and words, a sound volume, pitch and event.
void cue(const CallArgs &a, std::vector<double> *out) {
    const auto &playback = cut().playback;
    const int index = (int)a.at(1);
    if (!playback || index < 0) return;
    if (a.at(0) == 0 && index < playback->title_count()) {
        const daifilm::Title &title = playback->title(index);
        out->push_back(title.end - title.start);
        std::string words;
        for (const std::string &row : title.rows) words += (words.empty() ? "" : " ") + row;
        append_bytes(words, out);
    } else if (a.at(0) == 1 && index < playback->sound_count()) {
        const daifilm::Sound &sound = playback->sound(index);
        out->insert(out->end(), { sound.volume, sound.pitch });
        append_bytes(sound.event, out);
    }
}

const NumberCall NUMBERS[] = { { "cutscene_play", play }, { "cutscene_skip", skip }, { "cutscene_stop", stop } };
const ListCall LISTS[] = { { "cutscene_status", status }, { "cutscene_due", due },
                           { "cutscene_cue", cue },       { "camera_view", view } };

}  // namespace

CallTable cutscene_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame

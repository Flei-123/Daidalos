#include "plan.hpp"

#include "plan_brief.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daifilm {
namespace direction {
namespace {

const int FEWEST_BEATS = 2;
const float FADE_IN = 0.6f, FADE_OUT = 1.2f;

struct Planned {
    const Step *step = nullptr;
    int beats = 2, part = 0;
    std::string recipe;
};

// Every step in whole beats; one too long for the genre becomes several shots.
std::vector<Planned> cut(const Brief &brief, float beat) {
    std::vector<Planned> out;
    for (const Step &s : brief.steps) {
        const int beats = std::max(FEWEST_BEATS, (int)std::lround(s.seconds / beat));
        const int longest = std::max(FEWEST_BEATS, (int)(brief.genre->longest / beat));
        const int parts = (beats + longest - 1) / longest;
        for (int i = 0; i < parts; ++i) out.push_back({ &s, beats / parts + (i < beats % parts ? 1 : 0), i, "" });
    }
    return out;
}

std::string word_of(const std::string &recipe, const char *name) {
    const size_t at = recipe.find(std::string(name) + "=");
    if (at == std::string::npos) return "";
    const size_t from = at + std::string(name).size() + 1;
    return recipe.substr(from, recipe.find(' ', from) - from);
}

bool alike(const Planned &a, const Planned &b) {
    return a.step->subjects[0] == b.step->subjects[0] &&
           (word_of(a.recipe, "size") == word_of(b.recipe, "size") ||
            word_of(a.recipe, "angle") == word_of(b.recipe, "angle"));
}

// The next recipe of the genre that does not repeat the shot before.
std::string next_middle(const Genre &genre, const std::vector<Planned> &shots, size_t i, size_t *turn) {
    Planned trial = shots[i];
    for (size_t tried = 0; tried < genre.middle.size(); ++tried) {
        trial.recipe = genre.middle[(*turn)++ % genre.middle.size()].words;
        if (i == 0 || !alike(trial, shots[i - 1])) break;
    }
    return trial.recipe;
}

// Two who talk are seen over each other's shoulder, from one side of their line.
std::string dialogue_recipe(const Planned &p) {
    const Step &s = *p.step;
    const char *size = s.important || p.part ? "close" : "medium";
    return std::string("over=") + s.partner + " size=" + size + " move=push speed=2%";
}

void choose(const Brief &brief, std::vector<Planned> &shots) {
    const Genre &genre = *brief.genre;
    size_t turn = 0;
    for (size_t i = 0; i < shots.size(); ++i) {
        const Step &s = *shots[i].step;
        if (i == 0) shots[i].recipe = genre.opening.words;
        else if (i + 1 == shots.size()) shots[i].recipe = genre.ending.words;
        else if (!s.partner.empty()) shots[i].recipe = dialogue_recipe(shots[i]);
        else if (s.important && shots[i].part == 0) shots[i].recipe = genre.important.words;
        else shots[i].recipe = next_middle(genre, shots, i, &turn);
        // two subjects share the picture, which needs room
        if (s.subjects.size() > 1) shots[i].recipe = "size=full move=push speed=2%";
    }
}

std::string light_lines(const Genre &genre, const Step &s) {
    const std::string light = s.mood.empty() ? genre.light : mood_light(s.mood);
    return light.empty() ? "" : "  light " + s.subjects[0] + " " + light + "\n";
}

std::string say_lines(const Planned &p, float length) {
    if (p.part > 0) return "";
    std::string out;
    const float each = length / std::max<size_t>(1, p.step->says.size());
    for (size_t i = 0; i < p.step->says.size(); ++i) {
        char times[64];
        std::snprintf(times, sizeof(times), "  say %.2f %.2f ", i * each + 0.2f, (i + 1) * each - 0.1f);
        out += times + p.step->says[i] + "\n";
    }
    return out;
}

std::string shot_text(const Brief &brief, const Planned &p, size_t i, size_t count, float beat) {
    const Step &s = *p.step;
    char head[96];
    std::snprintf(head, sizeof(head), "\nshot s%02zu - +%dbeat", i + 1, p.beats);
    std::string out = head;
    if (!s.scene.empty()) out += " scene=" + s.scene;
    if (i == 0) out += " fade_in=" + std::to_string(FADE_IN).substr(0, 3);
    if (i + 1 == count) out += " fade_out=" + std::to_string(FADE_OUT).substr(0, 3);
    std::string who = s.subjects[0];
    if (s.subjects.size() > 1) who += "," + s.subjects[1];
    out += "\n  frame " + who + " " + p.recipe + (s.moving ? " move=track speed=0" : "") + "\n";
    return out + light_lines(*brief.genre, s) + say_lines(p, p.beats * beat);
}

}  // namespace

bool plan_film(const std::string &text, std::string *film, std::string *error) {
    Brief brief;
    if (!read_brief(text, &brief, error)) return false;
    const float bpm = brief.bpm > 0 ? brief.bpm : brief.genre->bpm, beat = 60 / bpm;
    std::vector<Planned> shots = cut(brief, beat);
    choose(brief, shots);
    char tempo[64];
    std::snprintf(tempo, sizeof(tempo), "tempo %g %d\n", bpm, brief.beats_per_bar);
    *film = std::string("# planned by film.plan: ") + brief.genre->name + "; change any line\n" + tempo;
    if (*brief.genre->effects) *film += std::string("effects ") + brief.genre->effects + "\n";
    for (const std::string &line : brief.head) *film += line + "\n";
    for (size_t i = 0; i < shots.size(); ++i) *film += shot_text(brief, shots[i], i, shots.size(), beat);
    return true;
}

}  // namespace direction
}  // namespace daifilm

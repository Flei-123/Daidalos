// Film settings and shot headers, and the table of statements.
#include "parse.hpp"

#include "parse_state.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace daifilm {
namespace {

typedef bool (*Statement)(Parsing &, const Line &);

bool film_only(Parsing &p, const Line &line) {
    return p.shot ? p.fail("'" + line.keyword + "' belongs before the first shot") : true;
}

bool statement_size(Parsing &p, const Line &line) {
    if (!film_only(p, line)) return false;
    Film &f = *p.film;
    if (line.words.size() != 1 || std::sscanf(line.words[0].c_str(), "%dx%d", &f.width, &f.height) != 2)
        return p.fail("size <width>x<height>");
    // h264 in yuv420p needs even sides
    if (f.width < 16 || f.height < 16 || f.width > 4096 || f.height > 4096 || (f.width & 1) || (f.height & 1))
        return p.fail("size: even numbers from 16 to 4096");
    return true;
}

bool statement_fps(Parsing &p, const Line &line) {
    float fps = 0;
    if (!film_only(p, line)) return false;
    if (line.words.size() != 1 || !parse_float(line.words[0], &fps) || fps < 1 || fps > 120)
        return p.fail("fps <1..120>");
    p.film->fps = (int)fps;
    return true;
}

bool statement_tempo(Parsing &p, const Line &line) {
    float bpm = 0, beats = 4;
    if (!film_only(p, line)) return false;
    if (line.words.empty() || !parse_float(line.words[0], &bpm) || bpm < 20 || bpm > 400 ||
        (line.words.size() > 1 && (!parse_float(line.words[1], &beats) || beats < 1)))
        return p.fail("tempo <beats per minute> [beats per bar]");
    p.film->bpm = p.clock.bpm = bpm;
    p.film->beats_per_bar = p.clock.beats_per_bar = (int)beats;
    return true;
}

bool statement_blur(Parsing &p, const Line &line) {
    if (!film_only(p, line)) return false;
    for (const auto &option : line.options) {
        float v = 0;
        if (!parse_float(option.second, &v)) return p.fail("blur samples=<n> shutter=<0..1>");
        if (option.first == "samples" && v >= 1 && v <= 64) p.film->samples = (int)v;
        else if (option.first == "shutter" && v >= 0 && v <= 1) p.film->shutter = v;
        else return p.fail("blur samples=<1..64> shutter=<0..1>");
    }
    return true;
}

bool statement_effects(Parsing &p, const Line &line) {
    std::string &effects = p.lane().effects;
    effects += (effects.empty() ? "" : " ") + line.rest;
    return true;
}

// Before the first shot: the scene shots use that name none.
bool statement_scene(Parsing &p, const Line &line) {
    if (line.words.size() != 1) return p.fail("scene <path>");
    (p.shot ? p.shot->scene : p.film->scene) = line.words[0];
    return true;
}

bool statement_bank(Parsing &p, const Line &line) {
    if (line.words.size() != 1) return p.fail("bank <path>");
    p.film->bank = line.words[0];
    return true;
}

bool statement_loudness(Parsing &p, const Line &line) {
    float lufs = 0;
    if (!film_only(p, line)) return false;
    if (line.words.size() != 1 || !parse_float(line.words[0], &lufs) || lufs < -40 || lufs > -8)
        return p.fail("loudness <-40..-8 LUFS>");
    p.film->loudness = lufs;
    return true;
}

bool statement_mark(Parsing &p, const Line &line) {
    if (line.words.empty() || (line.words.size() < 2 && !line.options.count("every"))) return p.fail("mark <name> <times | every=...>");
    // Marks count from the film's start wherever they are written.
    Shot *const current = p.shot;
    p.shot = nullptr;
    std::vector<double> times;
    const bool read = p.moments(line, 1, &times);
    p.shot = current;
    if (!read) return false;
    std::vector<double> &mark = p.marks[line.words[0]];
    mark.insert(mark.end(), times.begin(), times.end());
    std::sort(mark.begin(), mark.end());
    return true;
}

bool statement_global(Parsing &p, const Line &) {
    p.shot = nullptr;
    return true;
}

// The shot lines are read before everything else, so here one only gets current.
bool statement_shot(Parsing &p, const Line &line) {
    for (Shot &shot : p.film->shots)
        if (shot.line == line.number) p.shot = &shot;
    return true;
}

const struct { const char *keyword; Statement run; } STATEMENTS[] = {
    { "size", statement_size },     { "fps", statement_fps },       { "tempo", statement_tempo },
    { "blur", statement_blur },     { "effects", statement_effects }, { "scene", statement_scene },
    { "bank", statement_bank },     { "loudness", statement_loudness }, { "mark", statement_mark },
    { "global", statement_global },
    { "shot", statement_shot },     { "music", statement_music },   { "sound", statement_sound },
    { "say", statement_say },       { "style", statement_style },   { "pulse", statement_pulse },
    { "video", statement_video },   { "footage", statement_footage },
    { "frame", statement_frame },   { "light", statement_light },   { "allow", statement_allow },
};

bool fade_colour(Parsing &p, const std::string &value, float *out) {
    std::vector<float> rgb;
    if (!parse_numbers(value, &rgb) || rgb.size() != 3 ||
        std::any_of(rgb.begin(), rgb.end(), [](float v) { return v < 0 || v > 1; }))
        return p.fail("from= and to= take r,g,b of 0..1");
    std::copy(rgb.begin(), rgb.end(), out);
    return true;
}

bool shot_option(Parsing &p, Shot &shot, const std::string &name, const std::string &value, const Clock &clock) {
    if (name == "scene") { shot.scene = value; return true; }
    if (name == "subject") { shot.subject = value; return true; }
    if (name == "tired") { shot.tired = value != "0"; return true; }
    double *times[] = { &shot.fade_in, &shot.fade_out, &shot.dissolve, &shot.warmup, &shot.blink,
                        &shot.from_player, &shot.to_player };
    const char *names[] = { "fade_in", "fade_out", "dissolve", "warmup", "blink", "from_player", "to_player" };
    for (int i = 0; i < 7; ++i)
        if (name == names[i]) return p.time(value, clock, times[i]) && (*times[i] >= 0 || p.fail(name + " is below zero"));
    if (name == "from" || name == "to") return fade_colour(p, value, name == "from" ? shot.fade_in_from : shot.fade_out_to);
    float speed = 0;
    if (name != "speed" || !parse_float(value, &speed) || speed <= 0 || speed > 10)
        return p.fail("shot options: scene= subject= fade_in= from= fade_out= to= dissolve= warmup= speed= blink= tired=1 from_player= to_player=");
    shot.speed = speed;
    return true;
}

bool shot_header(Parsing &p, const Line &line) {
    if (line.words.size() != 3) return p.fail("shot <name> <start> <end> [options]");
    Shot shot;
    shot.name = line.words[0];
    shot.line = line.number;
    const Shot *before = p.film->shots.empty() ? nullptr : &p.film->shots.back();
    const double previous = before ? before->end : 0;
    if (line.words[1] == "-") shot.start = previous;
    else if (!p.time(line.words[1], p.clock, &shot.start)) return false;
    if (!line.words[2].empty() && line.words[2][0] == '+') {
        double length = 0;
        if (!p.time(line.words[2].substr(1), p.clock, &length)) return false;
        shot.end = shot.start + length;
    } else if (!p.time(line.words[2], p.clock, &shot.end)) {
        return false;
    }
    if (std::abs(shot.start - previous) > 1e-3)
        return p.fail("shots follow each other without gaps: this one has to start at " + std::to_string(previous) + " s");
    if (p.film->picture_at(shot.end) <= p.film->picture_at(shot.start)) return p.fail("a shot lasts at least one picture");
    shot.start = previous;
    for (const Shot &other : p.film->shots)
        if (other.name == shot.name) return p.fail("two shots are named '" + shot.name + "'");
    for (const auto &option : line.options)
        if (!shot_option(p, shot, option.first, option.second, p.clock)) return false;
    if (shot.dissolve > shot.end - shot.start || (shot.dissolve > 0 && !before))
        return p.fail("dissolve= needs a shot before it and must be shorter than the shot");
    p.film->shots.push_back(std::move(shot));
    return true;
}

bool fail_at(const Parsing &p, const Line &line, std::string *error) {
    *error = "line " + std::to_string(line.number) + ": " + p.why;
    return false;
}

std::vector<Line> read_lines(const std::string &text) {
    std::vector<Line> lines;
    std::istringstream in(text);
    std::string raw;
    Line line;
    for (int number = 1; std::getline(in, raw); ++number)
        if (split_line(raw, number, &line)) lines.push_back(line);
    return lines;
}

// Tempo and the shots' times come first: "%" and "end" of the film block need
// the film's length, and marks need the tempo.
bool read_frame(Parsing &p, const std::vector<Line> &lines, std::string *error) {
    for (const Line &line : lines) {
        if (line.keyword == "tempo" && !statement_tempo(p, line)) return fail_at(p, line, error);
        if (line.keyword == "fps" && !statement_fps(p, line)) return fail_at(p, line, error);
    }
    for (const Line &line : lines)
        if (line.keyword == "shot" && !shot_header(p, line)) return fail_at(p, line, error);
    if (p.film->shots.empty()) {
        *error = "a film needs at least one 'shot <name> <start> <end>'";
        return false;
    }
    return true;
}

bool finish(Film &film, std::string *error) {
    double before = 0;
    for (Shot &shot : film.shots) {
        // half of a blink closes the eyes in the shot before, half opens them in this one
        if (shot.blink / 2 > shot.end - shot.start || (before > 0 && shot.blink / 2 > before)) {
            *error = "shot '" + shot.name + "': blink= is longer than the shots around its cut";
            return false;
        }
        before = shot.end - shot.start;
        if (shot.scene.empty()) shot.scene = film.scene;
        if (shot.footage) shot.scene.clear();
        else if (shot.scene.empty()) {
            *error = "shot '" + shot.name + "' has no scene (scene=, or a 'scene' line before the first shot)";
            return false;
        }
    }
    std::stable_sort(film.sounds.begin(), film.sounds.end(),
                     [](const Sound &a, const Sound &b) { return a.time < b.time; });
    return true;
}

}  // namespace

Clock Parsing::block_clock() const {
    Clock c = clock;
    c.length = shot ? shot->end - shot->start : film->duration();
    return c;
}

bool parse_film(const std::string &text, Film *film, std::string *error) {
    *film = Film{};
    Parsing p;
    p.film = film;
    const std::vector<Line> lines = read_lines(text);
    if (!read_frame(p, lines, error)) return false;
    for (const Line &line : lines) {
        if (line.keyword == "tempo" || line.keyword == "fps") continue;
        Statement run = line.keyword.find('.') != std::string::npos ? statement_track : nullptr;
        for (const auto &entry : STATEMENTS)
            if (line.keyword == entry.keyword) run = entry.run;
        if (!run) p.why = "unknown statement '" + line.keyword + "'";
        if (!run || !run(p, line)) return fail_at(p, line, error);
    }
    return finish(*film, error);
}

}  // namespace daifilm

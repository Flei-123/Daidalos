#include "check.hpp"

#include "audio_mix.hpp"
#include "check_figures.hpp"
#include "check_report.hpp"
#include "check_titles.hpp"
#include "check_video.hpp"
#include "check_view.hpp"
#include "direction/review.hpp"
#include "export.hpp"
#include "moment.hpp"
#include "projector.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daifilm {
namespace {

const float BLACK_MEAN = 0.025f;        // mean brightness, 0..1
const float SILENT_SAMPLE = 0.005f;     // -46 dB of full scale
const float BURNT_PART = 0.2f;          // part of the pixels at full white
const float SPIKE = 0.1f;               // a block's brightness up and down again
const float SPIKE_PART = 0.05f;         // of the blocks
const float JERK_DEGREES = 2.5f;        // change of turning speed between pictures
const double CAPTION_SLACK = 0.3;       // seconds a voice may outlast what goes with it
const double CLEAR_DB = 6;              // a voice over music and sounds
const double HARDLY_DB = 0.5;           // nobody hears that difference
const int COLUMNS = 16, ROWS = 9;

struct Look {
    float mean = 0, burnt = 0;
    std::vector<float> blocks;
    dai_vec3 eye{}, direction{};
};

void measure(const Picture &picture, int width, int height, Look *look) {
    look->blocks.assign(COLUMNS * ROWS, 0);
    std::vector<int> counts(COLUMNS * ROWS, 0);
    size_t white = 0;
    double sum = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const uint8_t *p = &picture[((size_t)y * width + x) * 3];
            const float luma = (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255;
            sum += luma;
            white += p[0] >= 250 && p[1] >= 250 && p[2] >= 250;
            const int block = y * ROWS / height * COLUMNS + x * COLUMNS / width;
            look->blocks[block] += luma;
            ++counts[block];
        }
    for (size_t i = 0; i < counts.size(); ++i) look->blocks[i] /= (float)std::max(1, counts[i]);
    look->mean = (float)(sum / ((double)width * height));
    look->burnt = (float)white / (float)((size_t)width * height);
}

bool near_pulse(const Lane &lane, double time, double margin) {
    for (const Pulse &pulse : lane.pulses)
        for (double t : pulse.times)
            if (std::fabs(t - time) <= margin) return true;
    return false;
}

// b against its neighbours a and c.
bool flickers(const Look &a, const Look &b, const Look &c) {
    int spikes = 0;
    for (size_t i = 0; i < b.blocks.size(); ++i) {
        const float up = b.blocks[i] - a.blocks[i], down = b.blocks[i] - c.blocks[i];
        spikes += up * down > 0 && std::min(std::fabs(up), std::fabs(down)) > SPIKE;
    }
    return spikes > (int)(b.blocks.size() * SPIKE_PART);
}

float angle_between(dai_vec3 a, dai_vec3 b) {
    const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
    if (la <= 0 || lb <= 0) return 0;
    const float c = std::min(1.0f, std::max(-1.0f, (a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb)));
    return std::acos(c) * 57.29578f;
}

void judge_picture(const Film &film, const Shot &shot, double time, const Look &look, const daigame::Camera &camera,
                   Report &report) {
    if (look.mean < BLACK_MEAN) report.add("black", shot.name, time, "the picture is nearly black");
    if (look.burnt > BURNT_PART) report.add("burnt", shot.name, time, "a fifth of the picture is pure white");
    if (shot.footage) return;           // no camera: the rest is about the scene
    const std::string inside = camera_in(camera);
    // over a shoulder the camera is meant to be next to that figure
    const bool shoulder = shot.frame && shot.frame->over == inside;
    if (!inside.empty() && !shoulder) report.add("inside", shot.name, time, "the camera is in or against '" + inside + "'");
    const float aspect = (float)film.width / film.height;
    const std::string under = camera_under(camera, aspect);
    if (!under.empty()) report.add("under", shot.name, time, "the camera is under or cuts into " + under);
    // a framed shot cuts its subject on purpose; direction/review judges it by size
    const std::string subject = shot.frame ? "" : subject_of(shot);
    if (subject.empty()) return;
    const Framing framing = framing_of(camera, aspect, subject);
    if (framing == Framing::OUT) report.add("subject", shot.name, time, "'" + subject + "' is out of the picture");
    if (framing == Framing::CUT_OFF)
        report.add("subject", shot.name, time, "'" + subject + "' is cut off at the edge");
    if (framing == Framing::UNKNOWN)
        report.add("subject", shot.name, time, "'" + subject + "' is no node with something to see");
}

// Needs three pictures of one shot in a row.
void judge_motion(const Film &film, const Shot &shot, const Look &a, const Look &b, const Look &c, double time,
                  double step, Report &report) {
    const double local = time - shot.start;
    if (!near_pulse(shot, local, step * 2) && !near_pulse(film, time, step * 2) && flickers(a, b, c))
        report.add("flicker", shot.name, time, "brightness jumps for one picture");
    const bool shaking = std::any_of(shot.tracks.begin(), shot.tracks.end(),
                                     [](const Track &t) { return t.target == "cam.shake"; });
    const float before = angle_between(a.direction, b.direction), after = angle_between(b.direction, c.direction);
    const bool fast = shot.frame && (shot.frame->motion == direction::Motion::WHIP ||
                                     shot.frame->motion == direction::Motion::HANDHELD);
    if (!shaking && !fast && std::fabs(after - before) > JERK_DEGREES * (float)(step * film.fps))
        report.add("jerk", shot.name, time, "the camera turns with a jolt");
}

// The pictures of a shot the check looks at: every n-th, or with every = 0 only
// its first, middle and last one.
std::vector<int> pictures_of(const Film &film, const Shot &shot, int every) {
    const int first = film.picture_at(shot.start), last = film.picture_at(shot.end);
    if (every <= 0) return { first, (first + last) / 2, std::max(first, last - 1) };
    std::vector<int> out;
    for (int i = first; i < last; i += every) out.push_back(i);
    return out;
}

bool judge_shot(const Film &film, size_t index, int every, Projector &projector, Stage &stage, Report &report,
                direction::Review &review, std::string *error) {
    const Shot &shot = film.shots[index];
    Look looks[3];
    int seen = 0;
    Picture picture;
    Moment moment;
    for (int i : pictures_of(film, shot, every)) {
        const double time = i / (double)film.fps;
        if (!projector.still(shot, time, "", &picture, error) || !stage.show(shot, time, &moment, error)) return false;
        Look &look = looks[seen % 3];
        const daigame::Camera &camera = moment.view.camera;
        const int width = (int)dai_render_width(daigame::renderer()), height = (int)dai_render_height(daigame::renderer());
        measure(picture, width, height, &look);
        look.eye = camera.eye;
        look.direction = { camera.look.x - camera.eye.x, camera.look.y - camera.eye.y, camera.look.z - camera.eye.z };
        judge_picture(film, shot, time, look, camera, report);
        review.look(index, time, picture, width, height, moment, stage.director());
        ++seen;
        const double step = every / (double)film.fps;
        if (every > 0 && seen >= 3)
            judge_motion(film, shot, looks[(seen - 3) % 3], looks[(seen - 2) % 3], looks[(seen - 1) % 3],
                         time - step, step, report);
    }
    return true;
}

// "allow <kind>: why" of a shot takes its findings of that kind out.
void drop_allowed(const Film &film, std::vector<Finding> *findings) {
    const auto allowed = [&](const Finding &f) {
        return std::any_of(film.shots.begin(), film.shots.end(),
                           [&](const Shot &s) { return s.name == f.shot && s.allow.count(f.kind); });
    };
    findings->erase(std::remove_if(findings->begin(), findings->end(), allowed), findings->end());
}

void judge_cuts(const Film &film, Report &report) {
    if (film.bpm <= 0) return;
    const double beat = 60.0 / film.bpm;
    for (const Shot &shot : film.shots) {
        const double off = shot.start - std::round(shot.start / beat) * beat;
        if (std::fabs(off) <= 0.5 / film.fps + 1e-4) continue;
        char text[80];
        std::snprintf(text, sizeof(text), "the cut is %.2f s %s the beat", std::fabs(off), off > 0 ? "after" : "before");
        report.add("beat", shot.name, shot.start, text);
    }
}

// An event after the last picture is not in the track at all, which the mix cannot show.
void judge_late_sounds(const Film &film, Report &report) {
    for (const Sound &sound : film.sounds) {
        if (sound.time < film.duration()) continue;
        char text[160];
        std::snprintf(text, sizeof(text), "line %d: sound '%.48s' starts at %.2f s, after the film ends at %.2f s",
                      sound.line, sound.event.c_str(), sound.time, film.duration());
        report.add("sound", film.shots.back().name, film.duration(), text);
    }
}

// What is said has to fit the film and stay as long as its caption does.
void judge_voices(const Film &film, Report &report) {
    for (const Speech &line : film.speeches) {
        const double ends = line.start + line.seconds;
        char text[160];
        if (ends > film.duration() + CAPTION_SLACK)
            std::snprintf(text, sizeof(text), "line %d is still being said when the film ends at %.2f s: it takes until %.2f s",
                          line.line, film.duration(), ends);
        else if (line.captioned && ends > line.end + CAPTION_SLACK)
            std::snprintf(text, sizeof(text), "line %d: the caption goes at %.2f s, the voice at %.2f s", line.line,
                          line.end, ends);
        else continue;
        report.add("voice", film.shots[film.shot_at(line.start)].name, line.start, text);
    }
}

// Words the music or the storm beside them swallows.
void judge_clearness(const Film &film, const Mix &mix, Report &report) {
    for (size_t i = 0; i < mix.over_rest.size(); ++i) {
        const Speech &line = film.speeches[i];
        if (mix.over_rest[i] >= CLEAR_DB - HARDLY_DB) continue;
        char text[160];
        std::snprintf(text, sizeof(text), "line %d is %.0f dB %s what plays beside it, %.0f more make it clear: raise its "
                      "volume=, or lower the music (duck=) and the sounds", line.line, std::fabs(mix.over_rest[i]),
                      mix.over_rest[i] < 0 ? "below" : "above", CLEAR_DB - mix.over_rest[i]);
        report.add("voice", film.shots[film.shot_at(line.start)].name, line.start, text);
    }
}

bool judge_sound(const Film &film, const std::string &project, Report &report, std::string *error) {
    judge_late_sounds(film, report);
    judge_voices(film, report);
    Mix mix;
    if (!mix_film(film, project, bank_path(film, project), &mix, error)) return false;
    judge_clearness(film, mix, report);
    char text[120];
    const bool named = !film.music.empty() || !film.sounds.empty();
    const auto audible = [](float sample) { return std::fabs(sample) > SILENT_SAMPLE; };
    if (named && std::none_of(mix.stereo.begin(), mix.stereo.end(), audible)) {
        report.add("sound", film.shots.front().name, 0, "the film names music or sounds, but its sound track is silent");
        return true;
    }
    if (film.music.empty()) return true;
    if (mix.music_end >= 0 && mix.music_end < film.duration() - 0.5) {
        std::snprintf(text, sizeof(text), "the music ends at %.2f s, the pictures at %.2f s", mix.music_end,
                      film.duration());
        report.add("sound", film.shots.back().name, mix.music_end, text);
    } else if (mix.music_end < 0 && film.music.back().fade_out <= 0) {
        report.add("sound", film.shots.back().name, film.duration(),
                   "the music is longer than the film and cut off hard (music ... fade_out=1)");
    }
    return true;
}

}  // namespace

bool check_film(const Film &film, const std::string &project, int every, std::vector<Finding> *findings, std::vector<FootTrack> *feet,
                std::string *error) {
    findings->clear();
    Stage stage(film);
    if (!stage.check_names(error)) return false;
    Report report(findings, std::max(1, every) / (double)film.fps);
    direction::Review review(film, project, report);
    judge_cuts(film, report);
    if (!judge_sound(film, project, report, error) || !judge_titles(film, project, report, error)) return false;
    Projector projector(film, stage, project);
    bool made = true;
    if (judge_recordings(film, projector.screens(), report)) {
        for (size_t i = 0; i < film.shots.size(); ++i)
            if (!(made = judge_figures(film, film.shots[i], stage, report, feet, error) && judge_shot(film, i, every, projector, stage, report, review, error))) break;
        if (made) review.finish();
        if (made) judge_materials(film, projector.screens(), report);
    }
    projector.release();
    drop_allowed(film, findings);
    std::stable_sort(findings->begin(), findings->end(),
                     [](const Finding &a, const Finding &b) { return a.from < b.from; });
    return made;
}

}  // namespace daifilm

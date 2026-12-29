#include "speech.hpp"

#include "../motion/lips/read_aloud.hpp"
#include "paths.hpp"
#include "staging.hpp"

#include <algorithm>
#include <cstdio>
#include <map>

namespace daifilm {
namespace {

namespace lips = daimotion::lips;

const float CLOSED = 0.004f;        // a weight below it moves no lip

// The mouth of one line, from its first frame on.
struct Mouth {
    lips::Track track;
    double rate = lips::kLipFps;    // frames a second
    double seconds() const { return track.shapes.size() / rate; }
};

bool there(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (f) std::fclose(f);
    return f != nullptr;
}

std::string without_breaks(std::string text) {
    for (size_t at; (at = text.find("\\n")) != std::string::npos; ) text.replace(at, 2, " ");
    return text;
}

bool mouth_of(const Speech &line, const std::string &project, Mouth *out, std::string *error) {
    lips::Sound sound;
    std::vector<lips::Phone> phones;
    const std::string words = without_breaks(line.text), recording = in_project(project, line.voice);
    if (!line.voice.empty() && (words.empty() || there(recording)))
        return lips::read_wav(recording, sound, error) &&
               lips::lips_of(sound, words, line.lang, &phones, &out->track, error);
    if (!lips::read_aloud(words, line.lang, &sound, &phones, error)) return false;
    out->track = lips::track_of(sound, phones);
    out->rate *= std::max(1.0, out->seconds() / (line.end - line.start));
    return true;
}

// The weights of one shape as keys in the time of a shot; none while it stays closed.
std::vector<Key> keys_of(const Mouth &mouth, int shape, double start) {
    const auto &frames = mouth.track.shapes;
    const auto weight = [&](long i) { return i >= 0 && i < (long)frames.size() ? frames[(size_t)i][(size_t)shape] : 0.0f; };
    std::vector<Key> keys;
    for (long i = -1; i <= (long)frames.size(); ++i)
        if (std::max({ weight(i - 1), weight(i), weight(i + 1) }) > CLOSED)
            keys.push_back({ start + i / mouth.rate, { { weight(i) }, "", false } });
    return keys;
}

// The track the lines before this one began, a new one, or null where the author keys the shape.
Track *track_for(Film *film, Shot *shot, const std::string &target, int line) {
    for (Track &track : film->tracks)
        if (track.target == target) return nullptr;
    for (Track &track : shot->tracks)
        if (track.target == target) return track.if_there ? &track : nullptr;
    Track track;
    track.target = target;
    track.ease = Ease::LINEAR;
    track.line = line;
    track.if_there = true;
    shot->tracks.push_back(std::move(track));
    return &shot->tracks.back();
}

void add_mouth(Film *film, Shot *shot, const Speech &line, const Mouth &mouth) {
    for (int shape = 1; shape < lips::kShapes; ++shape) {       // 0 is silence, a mouth at rest
        const std::vector<Key> keys = keys_of(mouth, shape, line.start - shot->start);
        if (keys.empty()) continue;
        Track *track = track_for(film, shot, line.speaker + ".face." + lips::kShapeNames[shape], line.line);
        if (track) track->keys.insert(track->keys.end(), keys.begin(), keys.end());
    }
}

std::string at_line(const Speech &line) { return "line " + std::to_string(line.line) + ": "; }

bool meets(const Speech &line, const Shot &shot) { return line.start < shot.end && line.end > shot.start; }

// How long a recording nobody in the picture speaks takes; 0 where only the mixer can read it.
double seconds_of(const std::string &recording) {
    lips::Sound sound;
    std::string ignored;
    return there(recording) && lips::read_wav(recording, sound, &ignored) ? sound.samples.size() / (double)sound.rate : 0;
}

}  // namespace

bool let_speak(Film *film, const std::string &project, std::string *error) {
    std::stable_sort(film->speeches.begin(), film->speeches.end(),
                     [](const Speech &a, const Speech &b) { return a.start < b.start; });
    std::map<std::string, const Speech *> last;
    for (Speech &line : film->speeches) {
        if (line.speaker.empty()) {
            line.seconds = seconds_of(in_project(project, line.voice));
            continue;
        }
        Mouth mouth;
        if (!mouth_of(line, project, &mouth, error)) {
            *error = at_line(line) + *error;
            return false;
        }
        line.seconds = mouth.seconds();
        const Speech *&before = last[line.speaker];
        if (before && before->start + before->seconds > line.start) {
            *error = at_line(line) + line.speaker + " is still saying line " + std::to_string(before->line);
            return false;
        }
        before = &line;
        for (size_t i = 0; i < film->shots.size(); ++i) {
            // a shot stays in the picture while the next one dissolves in
            const double seen_to = film->shots[i].end + (i + 1 < film->shots.size() ? film->shots[i + 1].dissolve : 0);
            if (line.start < seen_to && line.start + line.seconds > film->shots[i].start)
                add_mouth(film, &film->shots[i], line, mouth);
        }
    }
    return true;
}

bool SpeakerSearch::look_in(const Shot &shot, std::string *error) {
    searched_.insert(&shot);
    if (shot.footage) return true;
    for (const Speech &line : film_.speeches) {
        if (line.speaker.empty() || !meets(line, shot)) continue;
        const dai_node node = dai_doc_find(daigame::document(), line.speaker.c_str());
        if (!node) continue;
        found_.insert(&line);
        if (daigame::can_speak(node)) continue;
        *error = at_line(line) + "by=" + line.speaker + ": the model has no mouth to speak with (docs/PEOPLE.md)";
        return false;
    }
    return true;
}

bool SpeakerSearch::found_all(std::string *error) const {
    for (const Speech &line : film_.speeches) {
        if (line.speaker.empty() || found_.count(&line)) continue;
        // a part of the film says nothing about the shots left out
        const bool everywhere = std::all_of(film_.shots.begin(), film_.shots.end(), [&](const Shot &shot) {
            return !meets(line, shot) || searched_.count(&shot);
        });
        if (!everywhere) continue;
        *error = at_line(line) + "by=" + line.speaker + ": no such node in the shots it is said in";
        return false;
    }
    return true;
}

}  // namespace daifilm

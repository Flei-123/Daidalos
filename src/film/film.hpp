// A film as data: what the text file says, with every time already in seconds.
#ifndef DAI_FILM_HPP
#define DAI_FILM_HPP

#include "direction/spec.hpp"
#include "title/title.hpp"
#include "track.hpp"

#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace daifilm {

// Adds `amount` to a value at each moment and lets it fade out again.
struct Pulse {
    std::string target;
    std::vector<float> amount;
    std::vector<double> times;      // seconds from the start of its block
    double decay = 0.2, attack = 0.0;
    int line = 0;
};

struct Sound {
    std::string event;
    double time = 0;                // film seconds
    float volume = 1, pitch = 1;
    int line = 0;
    bool optional = false;          // heard in the game itself: skipped if the bank has no such event
};

struct Music {
    std::string file;               // relative to the project
    double at = 0, offset = 0, fade_in = 0, fade_out = 0;
    float volume = 1;
    float duck = 0.4f;              // what is left of it while somebody speaks, 0..1
};

// Words somebody says (say ... by= voice=). Their caption is a title of its own.
struct Speech {
    std::string speaker;            // node whose mouth moves, "" = nobody in the picture
    std::string voice;              // the recording, relative to the project, "" = only the mouth
    std::string lang = "en";        // de or en: how the words sound
    std::string text;
    double start = 0, end = 0;      // film seconds of the caption
    bool captioned = true;
    double seconds = 0;             // how long it is really said, known after let_speak()
    float volume = 1;
    int line = 0;
};

// What a recording does when it has run out. UNSAID holds the last picture and
// is reported by film.check.
enum class Ending { UNSAID, HOLD, LOOP };

// A recording a material shows as its own light (a screen).
struct Video {
    std::string material;           // as the model or a .daimat path names it
    std::string file;               // a video, or a folder of numbered pictures
    double at = 0;                  // film seconds at which it starts to play
    double offset = 0;              // seconds into the recording at that moment
    double speed = 1;
    double fps = 0;                 // of a folder; 0 = the film's
    double aspect = 0;              // width / height of the surface, 0 = as the model's
    float white = 0.9f;             // how bright its white comes out, 0..1
    Ending ending = Ending::UNSAID;
    int line = 0;
};

// Tracks, pulses and recordings of one block: the whole film or one shot.
struct Lane {
    std::vector<Track> tracks;
    std::vector<Pulse> pulses;
    std::vector<Video> videos;
    std::string effects;            // render effects as dai_effects_parse() reads them
};

struct Shot : Lane {
    std::string name;
    double start = 0, end = 0;      // film seconds
    std::string scene;
    double fade_in = 0, fade_out = 0, dissolve = 0;
    float fade_in_from[3] = { 0, 0, 0 }, fade_out_to[3] = { 0, 0, 0 };    // white: a flash
    double warmup = 0;              // simulated before the first picture
    double speed = 1;               // of the simulation, below 1 is slow motion
    std::string subject;            // node that has to stay in the picture
    std::optional<direction::Frame> frame;      // the camera in film language
    std::vector<direction::LightSpec> lights;   // set lamps of this shot alone
    direction::Allowed allow;       // findings of film.check that are meant
    double blink = 0;               // the cut into this shot is a blink of so many seconds
    bool tired = false;             // a heavy blink that sags before the eyes stay open
    double from_player = 0;         // in a running game: seconds from the player's view into the shot's
    double to_player = 0;           // and at its end from the shot's view back into the player's
    // A finished picture or video over the whole frame instead of a scene; its
    // `material` is empty.
    std::optional<Video> footage;
    int line = 0;
};

struct Film : Lane {
    int width = 1920, height = 1080, fps = 30;
    double bpm = 0;                 // 0 = the file names no tempo
    int beats_per_bar = 4;
    std::string scene;              // of shots that name none
    std::string bank;               // sound bank, relative to the project
    double loudness = -16;          // LUFS the finished mix is brought to
    int samples = 8;                // pictures averaged into one
    double shutter = 0.5;           // part of a picture's time the shutter is open
    std::vector<Shot> shots;
    std::vector<Title> titles;
    std::vector<Sound> sounds;
    std::vector<Music> music;
    std::vector<Speech> speeches;

    double duration() const { return shots.empty() ? 0.0 : shots.back().end; }
    // First picture at or after `seconds`: the one rule for which pictures a span
    // holds. The slack absorbs times like 0.1 that have no exact binary value.
    int picture_at(double seconds) const { return (int)std::ceil(seconds * fps - 1e-6); }
    int pictures() const { return picture_at(duration()); }
    // First picture of `shot` that no longer shows the shot before it.
    int dissolved_at(const Shot &shot) const { return picture_at(shot.start + shot.dissolve); }
    // Index of the shot that is on screen at `time`.
    size_t shot_at(double time) const {
        size_t i = 0;
        while (i + 1 < shots.size() && time >= shots[i + 1].start - 1e-6) ++i;
        return i;
    }
};

}  // namespace daifilm

#endif

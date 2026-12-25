// A film as data: what the text file says, with every time already in seconds.
#ifndef DAI_FILM_HPP
#define DAI_FILM_HPP

#include <cmath>
#include <string>
#include <vector>

namespace daifilm {

enum class Ease { SMOOTH, LINEAR, IN, OUT, HOLD };

// One value at one moment: numbers, a word (clip, material), or "@Node+x,y,z".
struct Value {
    std::vector<float> numbers;     // for "@Node": the offset
    std::string word;               // for "@Node": the node's name
    bool follows_node = false;
};

struct Key {
    double time = 0;                // seconds from the start of its block
    Value value;
};

struct Track {
    std::string target;             // "cam.eye", "env.exposure", "Lamp.light.intensity"
    Ease ease = Ease::SMOOTH;
    std::vector<Key> keys;          // ascending in time
    int line = 0;
};

// Adds `amount` to a value at each moment and lets it fade out again.
struct Pulse {
    std::string target;
    std::vector<float> amount;
    std::vector<double> times;      // seconds from the start of its block
    double decay = 0.2, attack = 0.0;
    int line = 0;
};

struct Caption {
    double start = 0, end = 0;      // film seconds
    std::string text;
    float size = 0.05f;             // of the picture height
    float height = 0.86f;           // where the middle of the line sits, 0 = top
    float color[3] = { 1, 1, 1 };
};

struct Sound {
    std::string event;
    double time = 0;                // film seconds
    float volume = 1, pitch = 1;
    int line = 0;
};

struct Music {
    std::string file;               // relative to the project
    double at = 0, offset = 0, fade_in = 0, fade_out = 0;
    float volume = 1;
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
    double warmup = 0;              // simulated before the first picture
    double speed = 1;               // of the simulation, below 1 is slow motion
    std::string subject;            // node that has to stay in the picture
    int line = 0;
};

struct Film : Lane {
    int width = 1920, height = 1080, fps = 30;
    double bpm = 0;                 // 0 = the file names no tempo
    int beats_per_bar = 4;
    std::string scene;              // of shots that name none
    std::string bank;               // sound bank, relative to the project
    int samples = 8;                // pictures averaged into one
    double shutter = 0.5;           // part of a picture's time the shutter is open
    std::vector<Shot> shots;
    std::vector<Caption> captions;
    std::vector<Sound> sounds;
    std::vector<Music> music;

    // Enough shifted pictures to smooth every edge without another filter.
    bool averages_edges() const { return samples >= 4; }
    double duration() const { return shots.empty() ? 0.0 : shots.back().end; }
    // First picture at or after `seconds`: the one rule for which pictures a span
    // holds. The slack absorbs times like 0.1 that have no exact binary value.
    int picture_at(double seconds) const { return (int)std::ceil(seconds * fps - 1e-6); }
    int pictures() const { return picture_at(duration()); }
};

}  // namespace daifilm

#endif

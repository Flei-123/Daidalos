// A value that changes over time, as tracks and the options of titles write it.
#ifndef DAI_FILM_TRACK_HPP
#define DAI_FILM_TRACK_HPP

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
    bool if_there = false;          // left out in a scene that has no such node
};

}  // namespace daifilm

#endif

// What a shot says in film language (frame, light, allow), as data.
#ifndef DAI_FILM_DIRECTION_SPEC_HPP
#define DAI_FILM_DIRECTION_SPEC_HPP

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace daifilm {
namespace direction {

enum class Size { EXTREME_WIDE, WIDE, FULL, MEDIUM, CLOSE, DETAIL };
enum class Height { LOW, KNEE, EYE, HIGH, TOP, DUTCH };
enum class Motion { STATIC, PUSH, PULL, PAN, TILT, TRACK, ORBIT, CRANE, HANDHELD, WHIP, REVEAL, DOLLY_ZOOM };

struct Frame {
    std::vector<std::string> subjects;      // one or two of "Node" or "Node.joint"
    Size size = Size::MEDIUM;
    Height height = Height::EYE;
    Motion motion = Motion::STATIC;
    std::optional<float> angle;             // degrees from the way the subject looks, + to its left
    std::optional<float> lens;              // mm, as cam.lens
    std::optional<float> at;                // 0..1 across the picture, 0 = left edge
    std::optional<float> speed;             // the motion's own unit per second (docs/FILM.md)
    std::string over;                       // shoot over this node's shoulder
    std::string toward;                     // the partner the subject looks at, off screen
    bool other_side = false;                // cross the line between two on purpose
    bool deep = false;                      // keep everything sharp
    int line = 0;
};

struct LightSpec {
    std::string subject;                    // "Node" or "Node.joint"
    int style = 0;                          // index into the light styles
    std::optional<float> ratio;             // key to fill
    std::optional<float> color[3];
    float power = 1;                        // times the style's key
    int side = 0;                           // -1 key from the left of the picture, 1 from the right, 0 the style chooses
    int line = 0;
};

typedef std::map<std::string, std::string> Allowed;     // finding kind -> why it is meant

}  // namespace direction
}  // namespace daifilm

#endif

// The statements of the film language: frame, light, allow.
#include "../parse_state.hpp"
#include "vocabulary.hpp"

namespace daifilm {
namespace {

using namespace direction;

bool number_between(Parsing &p, const std::string &name, std::string text, float low, float high, float *out) {
    if (!text.empty() && text.back() == '%') text.pop_back();
    if (parse_float(text, out) && *out >= low && *out <= high) return true;
    char why[96];
    std::snprintf(why, sizeof(why), "%s= takes a number from %g to %g", name.c_str(), low, high);
    return p.fail(why);
}

bool optional_number(Parsing &p, const std::string &name, const std::string &text, float low, float high,
                     std::optional<float> *out) {
    float v = 0;
    if (!number_between(p, name, text, low, high, &v)) return false;
    *out = v;
    return true;
}

bool frame_word(Parsing &p, Frame &f, const std::string &name, const std::string &value) {
    if (name == "size") return size_named(value, &f.size) || p.fail("size= is " + size_words());
    if (name == "height") return height_named(value, &f.height) || p.fail("height= is " + height_words());
    if (name == "move") return motion_named(value, &f.motion) || p.fail("move= is " + motion_words());
    float degrees = 0;
    if (name != "angle") return false;
    if (!angle_named(value, &degrees) && !parse_float(value, &degrees))
        return p.fail("angle= is degrees or " + angle_words());
    f.angle = degrees;
    return true;
}

bool frame_option(Parsing &p, Frame &f, const std::string &name, const std::string &value) {
    if (name == "size" || name == "height" || name == "move" || name == "angle") return frame_word(p, f, name, value);
    if (name == "lens") return optional_number(p, name, value, 12, 300, &f.lens);
    if (name == "at") return optional_number(p, name, value, 0.05f, 0.95f, &f.at);
    if (name == "speed") return optional_number(p, name, value, 0, 200, &f.speed);
    if (name == "over") f.over = value;
    else if (name == "toward") f.toward = value;
    else if (name == "side") f.other_side = value == "other";
    else if (name == "focus") f.deep = value == "deep";
    else return p.fail("frame options: size= angle= height= lens= at= move= speed= over= toward= side=other focus=deep");
    return true;
}

bool light_option(Parsing &p, LightSpec &l, const std::string &name, const std::string &value) {
    if (name == "style") {
        l.style = light_style_named(value);
        return l.style >= 0 || p.fail("style= is " + style_words());
    }
    if (name == "ratio") return optional_number(p, name, value, 1, 64, &l.ratio);
    if (name == "power") return number_between(p, name, value, 0, 20, &l.power);
    if (name == "side") {
        l.side = value == "left" ? -1 : value == "right" ? 1 : 0;
        return l.side != 0 || p.fail("side= is left or right");
    }
    if (name != "color") return p.fail("light options: style= ratio= color= power= side=");
    float rgb[3];
    std::vector<float> own;
    if (parse_numbers(value, &own) && own.size() == 3) std::copy(own.begin(), own.end(), rgb);
    else if (!color_named(value, rgb)) return p.fail("color= is warm, neutral, cool, moon or r,g,b");
    for (int i = 0; i < 3; ++i) l.color[i] = rgb[i];
    return true;
}

}  // namespace

bool statement_frame(Parsing &p, const Line &line) {
    if (!p.shot) return p.fail("frame belongs into a shot");
    if (p.shot->frame) return p.fail("a shot has one frame line");
    if (line.words.size() != 1) return p.fail("frame <node[.joint]>[,<second>] [options]");
    direction::Frame f;
    f.line = line.number;
    f.subjects = comma_names(line.words[0]);
    if (f.subjects.empty() || f.subjects.size() > 2) return p.fail("frame takes one or two subjects");
    for (const auto &option : line.options)
        if (!frame_option(p, f, option.first, option.second)) return false;
    if (!f.over.empty() && f.subjects.size() > 1) return p.fail("over= frames one subject");
    p.shot->frame = f;
    // what the look and the checks call the subject of the shot
    if (p.shot->subject.empty()) p.shot->subject = f.subjects[0].substr(0, f.subjects[0].find('.'));
    return true;
}

bool statement_light(Parsing &p, const Line &line) {
    if (!p.shot) return p.fail("light belongs into a shot");
    if (line.words.size() != 1) return p.fail("light <node[.joint]> style=... [ratio= color= power= side=]");
    direction::LightSpec l;
    l.subject = line.words[0];
    l.line = line.number;
    for (const auto &option : line.options)
        if (!light_option(p, l, option.first, option.second)) return false;
    p.shot->lights.push_back(l);
    return true;
}

// "allow <finding>: why it is meant"
bool statement_allow(Parsing &p, const Line &line) {
    const size_t colon = line.rest.find(':');
    if (!p.shot || colon == std::string::npos) return p.fail("in a shot: allow <finding>: <why>");
    const std::string kind = line.rest.substr(0, colon);
    const size_t why = line.rest.find_first_not_of(' ', colon + 1);
    if (why == std::string::npos) return p.fail("allow needs the reason after the colon");
    p.shot->allow[kind] = line.rest.substr(why);
    return true;
}

}  // namespace daifilm

// Recordings: "video <material> <file|folder> [at= offset= speed= end= fps= white= aspect=]"
// on a material, "footage <file|folder> [at= offset= speed= end= fps=]" full screen.
#include "parse_state.hpp"

#include <cstdio>

namespace daifilm {
namespace {

bool number(const std::string &text, double low, double high, double *out) {
    float v = 0;
    if (!parse_float(text, &v) || v < low || v > high) return false;
    *out = v;
    return true;
}

// "16:9" or a plain number.
bool aspect_ratio(const std::string &text, double *out) {
    float w = 0, h = 0;
    char rest = 0;
    if (std::sscanf(text.c_str(), "%f:%f%c", &w, &h, &rest) == 2 && w > 0 && h > 0) {
        *out = w / h;
        return true;
    }
    return number(text, 0.05, 20, out);
}

bool video_option(Parsing &p, const std::string &name, const std::string &value, Video *video) {
    if (name == "at") return p.time(value, p.block_clock(), &video->at);
    if (name == "offset")
        return p.time(value, p.block_clock(), &video->offset) && (video->offset >= 0 || p.fail("offset is below zero"));
    if (name == "speed") return number(value, 0.01, 100, &video->speed) || p.fail("speed= is 0.01 to 100");
    if (name == "fps") return number(value, 1, 240, &video->fps) || p.fail("fps= is 1 to 240");
    if (name == "aspect") return aspect_ratio(value, &video->aspect) || p.fail("aspect= is like 16:9 or 1.5");
    double white = 0;
    if (name == "white") {
        if (!number(value, 0.05, 0.98, &white)) return p.fail("white= is 0.05 to 0.98");
        video->white = (float)white;
        return true;
    }
    if (name == "end" && (value == "hold" || value == "loop")) {
        video->ending = value == "loop" ? Ending::LOOP : Ending::HOLD;
        return true;
    }
    return p.fail("video options: at= offset= speed= end=hold|loop fps= white= aspect=");
}

}  // namespace

bool statement_video(Parsing &p, const Line &line) {
    if (line.words.size() != 2) return p.fail("video <material> <file or folder> [at= offset= speed= end=]");
    Video video;
    video.material = line.words[0];
    video.file = line.words[1];
    video.line = line.number;
    for (const auto &option : line.options)
        if (!video_option(p, option.first, option.second, &video)) return false;
    video.at += p.block_start();
    for (const Video &other : p.lane().videos)
        if (other.material == video.material) return p.fail("'" + video.material + "' already has a video in this block");
    p.lane().videos.push_back(std::move(video));
    return true;
}

bool statement_footage(Parsing &p, const Line &line) {
    if (!p.shot) return p.fail("'footage' belongs into a shot");
    if (line.words.size() != 1) return p.fail("footage <file or folder> [at= offset= speed= end= fps=]");
    if (p.shot->footage) return p.fail("the shot already has footage");
    if (line.options.count("white") || line.options.count("aspect"))
        return p.fail("white= and aspect= belong to 'video' on a material");
    Video video;
    video.file = line.words[0];
    video.line = line.number;
    for (const auto &option : line.options)
        if (!video_option(p, option.first, option.second, &video)) return false;
    video.at += p.block_start();
    p.shot->footage = std::move(video);
    return true;
}

}  // namespace daifilm

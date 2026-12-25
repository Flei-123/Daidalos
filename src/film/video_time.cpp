#include "video_time.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {

std::vector<const Video *> videos_of(const Film &film, const Shot &shot) {
    std::vector<const Video *> out;
    for (const Video &v : shot.videos) out.push_back(&v);
    for (const Video &v : film.videos)
        if (std::none_of(shot.videos.begin(), shot.videos.end(),
                         [&](const Video &own) { return own.material == v.material; }))
            out.push_back(&v);
    return out;
}

long video_step(const Video &video, double time, double rate) {
    const double seconds = video.offset + std::max(0.0, time - video.at) * video.speed;
    // the slack is for times like 7 / 30 that have no exact binary value
    return (long)std::floor(seconds * rate + 1e-6);
}

long video_picture(const Video &video, double time, long count, double rate) {
    if (count <= 0) return 0;
    const long step = video_step(video, time, rate);
    return video.ending == Ending::LOOP ? step % count : std::min(step, count - 1);
}

}  // namespace daifilm

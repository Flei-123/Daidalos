#include "check_video.hpp"

#include "video_time.hpp"

#include <cstdio>

namespace daifilm {
namespace {

// The shot a statement belongs to; the film block counts as the first shot.
const Shot &shot_of(const Film &film, const Video *video) {
    for (const Shot &shot : film.shots) {
        if (shot.footage && &*shot.footage == video) return shot;
        for (const Video &own : shot.videos)
            if (&own == video) return shot;
    }
    return film.shots.front();
}

bool readable(const Film &film, const Video &video, Screens &screens, Report &report) {
    std::string error;
    if (screens.source(video, &error)) return true;
    const Shot &shot = shot_of(film, &video);
    report.add("video", shot.name, shot.start, error);
    return false;
}

// Without an end= the last picture stands still, which is rarely meant.
void judge_length(const Film &film, const Shot &shot, const Video &video, Screens &screens, Report &report) {
    std::string error;
    const VideoSource *source = screens.source(video, &error);
    const double last = (film.picture_at(shot.end) - 1) / (double)film.fps;
    // a single picture is meant to stand
    if (!source || source->count() == 1 || video.ending != Ending::UNSAID ||
        video_step(video, last, source->rate()) < source->count())
        return;
    const double out = video.at + (source->count() / source->rate() - video.offset) / video.speed;
    char text[320];
    std::snprintf(text, sizeof(text), "the recording %.160s ends at %.2f s, the shot runs on to %.2f s "
                  "(end=hold or end=loop if that is meant)", video.file.c_str(), out, shot.end);
    report.add("video", shot.name, std::max(shot.start, out), text);
}

}  // namespace

bool judge_recordings(const Film &film, Screens &screens, Report &report) {
    bool all = true;
    for (const Video &video : film.videos) all = readable(film, video, screens, report) && all;
    for (const Shot &shot : film.shots) {
        for (const Video &video : shot.videos) all = readable(film, video, screens, report) && all;
        if (shot.footage) all = readable(film, *shot.footage, screens, report) && all;
    }
    if (!all) return false;
    for (const Shot &shot : film.shots) {
        if (shot.footage) {
            judge_length(film, shot, *shot.footage, screens, report);
            continue;
        }
        for (const Video *video : videos_of(film, shot)) judge_length(film, shot, *video, screens, report);
    }
    return true;
}

void judge_materials(const Film &film, const Screens &screens, Report &report) {
    for (const Video *video : screens.unseen()) {
        const Shot &shot = shot_of(film, video);
        report.add("video", shot.name, shot.start, "line " + std::to_string(video->line) + ": no material '" +
                   video->material + "' in any picture, so the recording is nowhere to see");
    }
}

}  // namespace daifilm

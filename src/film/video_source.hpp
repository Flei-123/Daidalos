// The pictures of one recording, one at a time: a video through ffmpeg
// (video_file.cpp), or one picture or a folder of numbered pictures read by the
// engine itself (video_pictures.cpp).
#ifndef DAI_FILM_VIDEO_SOURCE_HPP
#define DAI_FILM_VIDEO_SOURCE_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace daifilm {

struct Frame {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgb;
};

class VideoSource {
public:
    virtual ~VideoSource() = default;

    long count() const { return count_; }
    double rate() const { return rate_; }               // pictures per second
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }

    // Picture `index` of count(); asking in rising order is cheap. The frame
    // stays valid until the next call.
    virtual const Frame *read(long index, std::string *error) = 0;

protected:
    long count_ = 0;
    double rate_ = 0;
    uint32_t width_ = 0, height_ = 0;
};

// `folder_fps` is the rate of a folder's pictures. null with a reason.
std::unique_ptr<VideoSource> open_video(const std::string &path, double folder_fps, std::string *error);
std::unique_ptr<VideoSource> open_video_file(const std::string &path, std::string *error);
// `path` is a folder of numbered pictures or a single picture file.
std::unique_ptr<VideoSource> open_pictures(const std::string &path, double fps, std::string *error);
// PNG or JPEG by its name: what needs no ffmpeg.
bool is_picture_name(const std::string &name);

}  // namespace daifilm

#endif

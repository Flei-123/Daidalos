// A recording as a video file. ffmpeg decodes it at a constant rate into a pipe
// of PPM pictures; only the current one is in memory.
#include "video_source.hpp"

#include "ffmpeg.hpp"
#include "temp_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace daifilm {
namespace {

const long SKIP_BY_READING = 120;       // further ahead, ffmpeg drops the pictures itself
const size_t COUNT_SIDE = 16;           // pictures are counted as tiny gray ones

// The number in front of " fps," or " tbr," of ffmpeg's stream line.
double number_before(const std::string &line, const char *unit) {
    const size_t at = line.find(unit);
    if (at == std::string::npos) return 0;
    const size_t from = line.rfind(' ', at - 1);
    return std::atof(line.c_str() + (from == std::string::npos ? 0 : from));
}

// ffmpeg prints 29.97 for 30000/1001; counted at 29.97 a long recording would
// drift by a picture.
std::string exact_rate(double fps) {
    const double ntsc = fps * 1.001;
    if (std::fabs(fps - std::round(fps)) > 0.001 && std::fabs(ntsc - std::round(ntsc)) < 0.01)
        return std::to_string((long)std::round(ntsc)) + "000/1001";
    return std::to_string(fps);
}

std::string read_all(FILE *pipe) {
    std::string out;
    char buffer[4096];
    for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0;) out.append(buffer, n);
    return out;
}

// "P6\n<width> <height>\n255\n" and the bytes, as ffmpeg writes it.
bool read_ppm(FILE *pipe, Frame *frame) {
    unsigned width = 0, height = 0, top = 0;
    if (std::fscanf(pipe, "P6 %u %u %u", &width, &height, &top) != 3 || top != 255 || !width || !height ||
        std::fgetc(pipe) == EOF)
        return false;
    frame->width = width;
    frame->height = height;
    frame->rgb.resize((size_t)width * height * 3);
    return std::fread(frame->rgb.data(), 1, frame->rgb.size(), pipe) == frame->rgb.size();
}

class VideoFile : public VideoSource {
public:
    ~VideoFile() override { stop(); }

    bool open(const std::string &path, std::string *error) {
        path_ = path;
        ffmpeg_ = find_ffmpeg();
        if (ffmpeg_.empty()) {
            *error = "no ffmpeg to read " + path + " (set DAI_FFMPEG), or give a folder of pictures";
            return false;
        }
        if (!probe(error) || !count(error)) return false;
        const Frame *first = read(0, error);
        if (!first) return false;
        width_ = first->width;
        height_ = first->height;
        return true;
    }

    const Frame *read(long index, std::string *error) override {
        if (index == current_) return &frame_;
        if ((!pipe_ || index < next_ || index - next_ > SKIP_BY_READING) && !start(index, error)) return nullptr;
        while (next_ <= index) {
            if (!read_ppm(pipe_, &frame_)) {
                const std::string why = log_text(log_.path());
                *error = "cannot read picture " + std::to_string(next_) + " of " + path_ +
                         (why.empty() ? "" : ": " + why);
                current_ = -1;
                stop();
                return nullptr;
            }
            ++next_;
        }
        current_ = index;
        return &frame_;
    }

private:
    bool probe(std::string *error) {
        FILE *pipe = open_pipe(command("-hide_banner", "") + " 2>&1", true);
        const std::string text = pipe ? read_all(pipe) : "";
        if (pipe) close_pipe(pipe);         // fails by design: there is no output
        const size_t at = text.find("Video: ");
        if (at == std::string::npos) {
            *error = "no video in " + path_;
            return false;
        }
        const std::string line = text.substr(at, text.find('\n', at) - at);
        double fps = number_before(line, " fps,");
        if (fps <= 0) fps = number_before(line, " tbr,");
        if (fps <= 0 || fps > 240) fps = 30;
        rate_text_ = exact_rate(fps);
        const size_t slash = rate_text_.find('/');
        rate_ = slash == std::string::npos ? fps : std::atof(rate_text_.c_str()) / 1001.0;
        // swscale takes untagged video for BT.601; recordings of today are 709
        tagged_ = false;
        for (const char *tag : { "bt709", "bt470", "smpte170", "bt2020" })
            tagged_ = tagged_ || line.find(tag) != std::string::npos;
        return true;
    }

    // Decoding everything once is the only exact answer to how long it is.
    bool count(std::string *error) {
        const std::string side = std::to_string(COUNT_SIDE);
        FILE *pipe = open_pipe(command("-loglevel error", " -map 0:v:0 -an -vf fps=" + rate_text_ + ",scale=" + side +
                                       ":" + side + " -f rawvideo -pix_fmt gray -") + " 2>" + shell_quoted(log_.path()),
                               true);
        const size_t bytes = pipe ? read_all(pipe).size() : 0;
        const bool ended_well = pipe && close_pipe(pipe) == 0;
        count_ = (long)(bytes / (COUNT_SIDE * COUNT_SIDE));
        if (ended_well && count_ > 0) return true;
        *error = "cannot decode " + path_ + " " + log_text(log_.path());
        return false;
    }

    bool start(long index, std::string *error) {
        stop();
        std::string filter = "fps=" + rate_text_;
        // dropped behind the rate filter, so that picture n is the same one as
        // when everything is read; the new time stamps keep ffmpeg from filling
        if (index > 0) filter += ",select=gte(n\\," + std::to_string(index) + "),setpts=N/(" + rate_text_ + ")/TB";
        filter += std::string(",scale=flags=accurate_rnd+full_chroma_int") +
                  (tagged_ ? "" : ":in_color_matrix=bt709") + ",format=rgb24";
        pipe_ = open_pipe(command("-loglevel error", " -map 0:v:0 -an -vf \"" + filter + "\" -c:v ppm -f image2pipe -") +
                          " 2>" + shell_quoted(log_.path()), true);
        next_ = index;
        current_ = -1;
        if (!pipe_) *error = "cannot start ffmpeg";
        return pipe_ != nullptr;
    }

    std::string command(const std::string &global, const std::string &output) const {
        return shell_quoted(ffmpeg_) + " " + global + " -nostdin -i " + shell_quoted(path_) + output;
    }

    void stop() {
        if (pipe_) close_pipe(pipe_);
        pipe_ = nullptr;
    }

    std::string path_, ffmpeg_, rate_text_;
    bool tagged_ = false;
    FILE *pipe_ = nullptr;
    long next_ = 0, current_ = -1;
    Frame frame_;
    TempFile log_{ "video.log" };
};

}  // namespace

std::unique_ptr<VideoSource> open_video_file(const std::string &path, std::string *error) {
    auto video = std::make_unique<VideoFile>();
    if (!video->open(path, error)) return nullptr;
    return video;
}

}  // namespace daifilm

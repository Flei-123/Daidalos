#include "encoder.hpp"

#include "dai_png.hpp"

#include <csignal>
#include <cstdlib>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

namespace daifilm {
namespace {

#ifdef _WIN32
FILE *open_pipe(const std::string &command) {
    // cmd.exe strips the outer quotes of a line that begins with one
    return _popen(("\"" + command + "\"").c_str(), "wb");
}
int close_pipe(FILE *f) { return _pclose(f); }
std::string quoted(const std::string &text) { return "\"" + text + "\""; }
const char *const NO_OUTPUT = " >NUL 2>&1";
void make_folder(const std::string &path) { _mkdir(path.c_str()); }
#else
FILE *open_pipe(const std::string &command) {
    // an ffmpeg that gives up must end in an error message, not end us
    std::signal(SIGPIPE, SIG_IGN);
    return popen(command.c_str(), "w");
}
int close_pipe(FILE *f) { return pclose(f); }
std::string quoted(const std::string &text) {
    std::string out = "'";
    for (char c : text) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}
const char *const NO_OUTPUT = " >/dev/null 2>&1";
void make_folder(const std::string &path) { mkdir(path.c_str(), 0755); }
#endif

bool ends_in(const std::string &text, const std::string &end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

std::string command_line(const std::string &ffmpeg, const std::string &out, const VideoFormat &f,
                         const std::string &wav, const std::string &log) {
    char input[160], length[64];
    std::snprintf(input, sizeof(input), " -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i -",
                  f.width, f.height, f.fps);
    std::snprintf(length, sizeof(length), " -t %.6f", f.seconds);
    std::string line = quoted(ffmpeg) + input;
    if (!wav.empty()) line += " -i " + quoted(wav) + " -c:a aac -b:a 192k";
    // the matrix, the range and their tags have to agree or players shift the colours
    line += " -vf scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,"
            // newer ffmpeg takes these from the pictures, not from the output options below
            "setparams=color_primaries=bt709:color_trc=bt709 -c:v libx264 -preset slow -crf 14"
            // spends its bits on dark gradients, which otherwise break into blocks
            " -x264-params aq-mode=3:deblock=-1,-1"
            " -color_primaries bt709 -color_trc bt709 -colorspace bt709 -color_range tv";
    // no dates or program versions in the file: the same film gives the same bytes
    line += " -map_metadata -1 -fflags +bitexact -flags:v +bitexact -flags:a +bitexact -movflags +faststart";
    return line + length + " " + quoted(out) + " 2>" + quoted(log);
}

}  // namespace

std::string find_ffmpeg() {
    const char *named = std::getenv("DAI_FFMPEG");
    const std::string ffmpeg = named && *named ? named : "ffmpeg";
#ifdef _WIN32
    const std::string probe = "\"" + quoted(ffmpeg) + " -version" + NO_OUTPUT + "\"";
#else
    const std::string probe = quoted(ffmpeg) + " -version" + NO_OUTPUT;
#endif
    return std::system(probe.c_str()) == 0 ? ffmpeg : "";
}

Encoder::~Encoder() {
    if (pipe_) close_pipe(pipe_);
}

std::string Encoder::failure() const {
    std::string text = "ffmpeg failed";
    if (FILE *f = std::fopen(log_.path().c_str(), "rb")) {
        char buffer[600];
        const size_t n = std::fread(buffer, 1, sizeof(buffer), f);
        std::fclose(f);
        if (n) text += ": " + std::string(buffer, n);
    }
    return text;
}

bool Encoder::open(const std::string &out, const VideoFormat &format, const std::string &wav, std::string *error) {
    format_ = format;
    if (!ends_in(out, ".mp4")) {
        folder_ = out;
        make_folder(folder_);
        return true;
    }
    const std::string ffmpeg = find_ffmpeg();
    if (ffmpeg.empty()) {
        *error = "no ffmpeg for an .mp4 (set DAI_FFMPEG), or give out= a folder for single pictures and audio.wav";
        return false;
    }
    pipe_ = open_pipe(command_line(ffmpeg, out, format, wav, log_.path()));
    if (!pipe_) *error = "cannot start ffmpeg";
    return pipe_ != nullptr;
}

bool Encoder::add(const Picture &picture, std::string *error) {
    if (pipe_) {
        if (std::fwrite(picture.data(), 1, picture.size(), pipe_) == picture.size()) return true;
        *error = failure();
        return false;
    }
    std::vector<uint8_t> rgba((size_t)format_.width * format_.height * 4, 255);
    for (size_t i = 0, o = 0; i < picture.size(); i += 3, o += 4) {
        rgba[o] = picture[i];
        rgba[o + 1] = picture[i + 1];
        rgba[o + 2] = picture[i + 2];
    }
    char name[32];
    std::snprintf(name, sizeof(name), "/f%05d.png", written_++);
    if (daiimg::write_png_rgb((folder_ + name).c_str(), rgba.data(), format_.width, format_.height)) return true;
    *error = "cannot write " + folder_ + name;
    return false;
}

bool Encoder::close(std::string *error) {
    if (!pipe_) return true;
    const int status = close_pipe(pipe_);
    pipe_ = nullptr;
    if (status == 0) return true;
    *error = failure();
    return false;
}

}  // namespace daifilm

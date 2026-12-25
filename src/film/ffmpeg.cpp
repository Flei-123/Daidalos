#include "ffmpeg.hpp"

#include <csignal>
#include <cstdlib>

namespace daifilm {

#ifdef _WIN32
FILE *open_pipe(const std::string &command, bool reading) {
    // cmd.exe strips the outer quotes of a line that begins with one
    return _popen(("\"" + command + "\"").c_str(), reading ? "rb" : "wb");
}
int close_pipe(FILE *pipe) { return _pclose(pipe); }
std::string shell_quoted(const std::string &text) { return "\"" + text + "\""; }
#else
FILE *open_pipe(const std::string &command, bool reading) {
    // an ffmpeg that gives up must end in an error message, not end us
    std::signal(SIGPIPE, SIG_IGN);
    return popen(command.c_str(), reading ? "r" : "w");
}
int close_pipe(FILE *pipe) { return pclose(pipe); }
std::string shell_quoted(const std::string &text) {
    std::string out = "'";
    for (char c : text) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}
#endif

std::string find_ffmpeg() {
    const char *named = std::getenv("DAI_FFMPEG");
    const std::string ffmpeg = named && *named ? named : "ffmpeg";
#ifdef _WIN32
    const std::string probe = "\"" + shell_quoted(ffmpeg) + " -version >NUL 2>&1\"";
#else
    const std::string probe = shell_quoted(ffmpeg) + " -version >/dev/null 2>&1";
#endif
    return std::system(probe.c_str()) == 0 ? ffmpeg : "";
}

std::string log_text(const std::string &path) {
    char buffer[600];
    size_t n = 0;
    if (FILE *f = std::fopen(path.c_str(), "rb")) {
        n = std::fread(buffer, 1, sizeof(buffer), f);
        std::fclose(f);
    }
    return std::string(buffer, n);
}

}  // namespace daifilm

// Running ffmpeg, for the video a film becomes and for the recordings in it.
#ifndef DAI_FILM_FFMPEG_HPP
#define DAI_FILM_FFMPEG_HPP

#include <cstdio>
#include <string>

namespace daifilm {

// The ffmpeg to use: $DAI_FFMPEG or "ffmpeg" on the path; "" when neither runs.
std::string find_ffmpeg();
// One argument of a command line.
std::string shell_quoted(const std::string &text);
// A command whose stdin is written (`reading` false) or whose stdout is read,
// both in binary. Close with close_pipe(), which gives the exit status.
FILE *open_pipe(const std::string &command, bool reading);
int close_pipe(FILE *pipe);
// The first bytes of a log ffmpeg wrote, for an error message; "" when empty.
std::string log_text(const std::string &path);

}  // namespace daifilm

#endif

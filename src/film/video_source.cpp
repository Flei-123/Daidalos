#include "video_source.hpp"

#include <sys/stat.h>

namespace daifilm {

std::unique_ptr<VideoSource> open_video(const std::string &path, double folder_fps, std::string *error) {
    struct stat info{};
    if (stat(path.c_str(), &info) != 0) {
        *error = "no recording " + path;
        return nullptr;
    }
    if ((info.st_mode & S_IFMT) == S_IFDIR || is_picture_name(path)) return open_pictures(path, folder_fps, error);
    return open_video_file(path, error);
}

}  // namespace daifilm

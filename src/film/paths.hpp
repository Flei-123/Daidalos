// Files a film names are relative to the project, unless rooted.
#ifndef DAI_FILM_PATHS_HPP
#define DAI_FILM_PATHS_HPP

#include <string>

namespace daifilm {

inline std::string in_project(const std::string &project, const std::string &file) {
    const bool rooted = !file.empty() && (file[0] == '/' || file[0] == '\\' || (file.size() > 1 && file[1] == ':'));
    return rooted ? file : project + "/" + file;
}

}  // namespace daifilm

#endif

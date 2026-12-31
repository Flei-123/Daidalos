#include "export.hpp"

#include <cctype>
#include <cstdio>

namespace daicad {

std::string file_kind(const std::string &path) {
    const size_t dot = path.rfind('.');
    std::string kind = dot == std::string::npos ? "" : path.substr(dot + 1);
    for (char &c : kind) c = (char)std::tolower((unsigned char)c);
    return kind;
}

bool write_file(const std::string &path, const std::string &bytes, std::string *error) {
    const std::string partial = path + ".part";
    std::FILE *f = std::fopen(partial.c_str(), "wb");
    bool good = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f && std::fclose(f) != 0) good = false;
    if (good) {
        std::remove(path.c_str());      /* rename does not replace on Windows */
        good = std::rename(partial.c_str(), path.c_str()) == 0;
    }
    if (!good) {
        std::remove(partial.c_str());
        *error = "cannot write " + path;
    }
    return good;
}

}  // namespace daicad

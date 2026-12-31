#include "export.hpp"

#include <cstdio>

namespace daicad {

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

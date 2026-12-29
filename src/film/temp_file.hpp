// A scratch file in a folder of its own that leaves with its owner.
#ifndef DAI_FILM_TEMP_FILE_HPP
#define DAI_FILM_TEMP_FILE_HPP

#include "../dai_temp_dir.hpp"

#include <cstdio>
#include <string>

namespace daifilm {

class TempFile {
public:
    explicit TempFile(const std::string &name) : folder_("dai-film-"), path_(folder_.file(name)) {}

    const std::string &path() const { return path_; }

    bool write(const std::string &text) const {
        FILE *f = std::fopen(path_.c_str(), "wb");
        if (!f) return false;
        const bool written = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        return std::fclose(f) == 0 && written;
    }

private:
    const dai::TempDir folder_;
    const std::string  path_;
};

}  // namespace daifilm

#endif

// A scratch file in the system's temporary folder that leaves with its owner.
#ifndef DAI_FILM_TEMP_FILE_HPP
#define DAI_FILM_TEMP_FILE_HPP

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace daifilm {

class TempFile {
public:
    explicit TempFile(const std::string &name) {
        const char *folder = nullptr;
        for (const char *variable : { "TMPDIR", "TEMP", "TMP" })
            if (!folder || !*folder) folder = std::getenv(variable);
        // the clock keeps two exports running at once apart
        const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        path_ = std::string(folder && *folder ? folder : "/tmp") + "/dai-" + std::to_string(stamp) + "-" + name;
    }
    TempFile(const TempFile &) = delete;
    TempFile &operator=(const TempFile &) = delete;
    ~TempFile() { std::remove(path_.c_str()); }

    const std::string &path() const { return path_; }

    bool write(const std::string &text) const {
        FILE *f = std::fopen(path_.c_str(), "wb");
        if (!f) return false;
        const bool written = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        return std::fclose(f) == 0 && written;
    }

private:
    std::string path_;
};

}  // namespace daifilm

#endif

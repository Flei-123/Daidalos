// The one way to get scratch space: a new, empty folder of one's own in the
// system's temporary folder. Two runs at once never share a name.
#ifndef DAI_TEMP_DIR_HPP
#define DAI_TEMP_DIR_HPP

#include <chrono>
#include <filesystem>
#include <string>

namespace dai {

/* A name of the moment in the temporary folder; nothing is created. */
inline std::filesystem::path temp_path(const std::string &prefix) {
    std::error_code failed;
    const std::filesystem::path root = std::filesystem::temp_directory_path(failed);
    const long long stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    return (failed ? std::filesystem::path(".") : root) / (prefix + std::to_string(stamp));
}

/* "" when there is no temporary folder to write into. */
inline std::string make_temp_dir(const std::string &prefix) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const std::filesystem::path path = temp_path(prefix);
        std::error_code error;
        /* false when it exists already, also when another process just made it */
        if (std::filesystem::create_directory(path, error)) return path.generic_string();
    }
    return std::string();
}

/* A folder that leaves with its owner, with everything in it. */
class TempDir {
public:
    explicit TempDir(const std::string &prefix) : path_(make_temp_dir(prefix)) {}
    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
    ~TempDir() {
        std::error_code ignored;
        if (!path_.empty()) std::filesystem::remove_all(path_, ignored);
    }

    bool ok() const { return !path_.empty(); }
    /* A name inside it; nothing is created. */
    std::string file(const std::string &name) const { return path_ + "/" + name; }

private:
    std::string path_;
};

} // namespace dai

#endif

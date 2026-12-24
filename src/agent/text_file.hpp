// Whole-file text IO for state files, check lists and scripts.
#ifndef DAI_AGENT_TEXT_FILE_HPP
#define DAI_AGENT_TEXT_FILE_HPP

#include <cstdio>
#include <filesystem>
#include <string>

namespace daiagent {

inline bool read_text(const std::string &path, std::string *out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->clear();
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0; ) out->append(buf, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

inline bool write_text(const std::string &path, const std::string &text) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool written = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && written;
}

inline std::string parent_dir(const std::string &path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash + 1);
}

// Creates every directory a file at `path` needs.
inline bool make_parent_dirs(const std::string &path) {
    std::error_code failed;
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, failed);
    return !failed;
}

}  // namespace daiagent

#endif

// Files by UTF-8 path, on every system.
#ifndef DAI_FILE_HPP
#define DAI_FILE_HPP

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <unistd.h>
#endif

namespace daifile {

/* Windows reads a path given to fopen() in the machine's code page, so one with
 * an umlaut or a Cyrillic letter would not open. This program carries UTF-8. */
inline FILE *open(const char *path, const char *mode) {
#ifdef _WIN32
    const auto wide = [](const char *text) {
        std::vector<wchar_t> out((size_t)MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0) + 1);
        MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), (int)out.size());
        return out;
    };
    return _wfopen(wide(path).data(), wide(mode).data());
#else
    return std::fopen(path, mode);
#endif
}

inline bool read(const char *path, std::vector<uint8_t> *out) {
    FILE *f = open(path, "rb");
    if (!f) return false;
    out->clear();
    uint8_t part[65536];
    for (size_t n; (n = std::fread(part, 1, sizeof(part), f)) > 0;) out->insert(out->end(), part, part + n);
    const bool whole = !std::ferror(f);
    std::fclose(f);
    return whole;
}

inline bool write(const char *path, const void *data, size_t size) {
    FILE *f = open(path, "wb");
    if (!f) return false;
    const bool written = std::fwrite(data, 1, size, f) == size;
    return std::fclose(f) == 0 && written;
}

/* For files several programs share (the caches): written beside its name and moved there, so
 * that nobody reads half a file. The name in between carries the process and a count: two
 * writers of one file must not share it. */
inline bool replace(const std::string &path, const void *data, size_t size) {
    static std::atomic<unsigned> count{ 0 };
#ifdef _WIN32
    const unsigned long process = GetCurrentProcessId();
#else
    const unsigned long process = (unsigned long)getpid();
#endif
    const std::string draft = path + "." + std::to_string(process) + "-" + std::to_string(++count) + ".part";
    bool done = write(draft.c_str(), data, size);
#ifdef _WIN32
    const auto wide = [](const std::string &text) {
        std::wstring out((size_t)MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &out[0], (int)out.size());
        return out;
    };
    done = done && MoveFileExW(wide(draft).c_str(), wide(path).c_str(), MOVEFILE_REPLACE_EXISTING);
#else
    done = done && std::rename(draft.c_str(), path.c_str()) == 0;
#endif
    if (!done) std::remove(draft.c_str());
    return done;
}

} // namespace daifile

#endif

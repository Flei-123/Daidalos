#include "platform.hpp"

#include <chrono>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace daiagent {
namespace {

std::filesystem::path temp_root() {
    std::error_code failed;
    const std::filesystem::path root = std::filesystem::temp_directory_path(failed);
    return failed ? std::filesystem::path(".") : root;
}

long long stamp() { return std::chrono::high_resolution_clock::now().time_since_epoch().count(); }

}  // namespace

std::string make_temp_dir(const std::string &prefix) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const std::filesystem::path path = temp_root() / (prefix + std::to_string(stamp() + attempt));
        std::error_code failed;
        // false when it exists already: then another name
        if (std::filesystem::create_directory(path, failed)) return path.generic_string();
    }
    return std::string();
}

#ifdef _WIN32

double resident_mb() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return (double)counters.WorkingSetSize / (1024.0 * 1024.0);
}

FILE *open_scratch_file() {
    // tmpfile() of Windows writes into the root of the drive, which needs an
    // administrator; "D" deletes the file on close
    const std::string path = (temp_root() / ("dai-" + std::to_string(stamp()) + ".log")).string();
    return std::fopen(path.c_str(), "w+bTD");
}

long read_at(FILE *file, char *out, size_t length, long offset) {
    const int fd = _fileno(file);
    const long back = _lseek(fd, 0, SEEK_CUR);
    if (back < 0 || _lseek(fd, offset, SEEK_SET) < 0) return -1;
    const long got = _read(fd, out, (unsigned)length);
    _lseek(fd, back, SEEK_SET);
    return got;
}

#else

double resident_mb() {
    FILE *f = std::fopen("/proc/self/statm", "r");
    if (!f) return 0;
    long total = 0, resident = 0;
    const int read = std::fscanf(f, "%ld %ld", &total, &resident);
    std::fclose(f);
    return read == 2 ? (double)resident * (double)sysconf(_SC_PAGESIZE) / (1024.0 * 1024.0) : 0;
}

FILE *open_scratch_file() { return std::tmpfile(); }

long read_at(FILE *file, char *out, size_t length, long offset) {
    return (long)pread(fileno(file), out, length, offset);
}

#endif

}  // namespace daiagent

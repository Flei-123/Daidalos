#include "texture_pack.hpp"

#include "picture_swap.hpp"

#include "../../dai_temp_dir.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>

namespace fs = std::filesystem;

namespace daiagent {
namespace {

void set_environment(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

// The game without a window: what the start scene shows and every material and model land in `cache`.
bool fill_cache(const std::string &runtime, const std::string &archive, const std::string &scratch) {
    const char *before = std::getenv("DAI_TEXTURE_CACHE");
    const std::string kept = before ? before : "";
    set_environment("DAI_TEXTURE_CACHE", (fs::path(scratch) / "cache").string().c_str());
    std::string command = "\"" + runtime + "\" \"" + archive + "\" --headless 2 --all-textures --save-dir \"" + scratch +
                          "\" --shot \"" + (fs::path(scratch) / "shot.ppm").string() + "\"";
#ifdef _WIN32
    command = "\"" + command + " >NUL 2>&1\"";      // cmd.exe strips one pair of quotes
#else
    command += " >/dev/null 2>&1";
#endif
    const bool ok = std::system(command.c_str()) == 0;
    set_environment("DAI_TEXTURE_CACHE", before ? kept.c_str() : nullptr);
    return ok;
}

// manifest.json: the files of textures.pack in order; the version names the browser's cache entry.
unsigned write_pack(const fs::path &cache, const fs::path &folder) {
    std::vector<fs::path> files;
    std::error_code failed;
    for (const auto &entry : fs::directory_iterator(cache, failed))
        if (entry.path().extension() == ".ktx2") files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    std::ofstream pack(folder / "textures.pack", std::ios::binary);
    std::string list;
    unsigned long long hash = 1469598103934665603ULL;       // FNV-1a over names and sizes
    for (const fs::path &file : files) {
        std::ifstream in(file, std::ios::binary);
        pack << in.rdbuf();
        const std::string item = "[\"" + file.filename().string() + "\"," + std::to_string(fs::file_size(file)) + "]";
        for (char c : item) hash = (hash ^ (unsigned char)c) * 1099511628211ULL;
        list += (list.empty() ? "" : ",") + item;
    }
    const auto archive_time = fs::last_write_time(folder / "game.dpk", failed).time_since_epoch().count();
    std::ofstream manifest(folder / "manifest.json", std::ios::binary);
    manifest << "{\"version\":\"" << hash << "-" << archive_time << "\",\"textures\":[" << list << "]}\n";
    return pack && manifest ? (unsigned)files.size() : 0;
}

}  // namespace

unsigned pack_textures(const std::string &runtime, const std::string &archive, const std::string &folder,
                       std::string *warning) {
    const dai::TempDir scratch("dai-export");
    const bool drawn = scratch.ok() && fill_cache(runtime, archive, scratch.file("."));
    std::string swap_failed;
    if (drawn && !swap_in_references(archive, scratch.file("cache"), &swap_failed))
        *warning = "source pictures stay in the archive: " + swap_failed;
    const unsigned count = write_pack(fs::path(scratch.file("cache")), folder);
    if (!drawn || !count)
        *warning = "textures not prepared (" + runtime + " could not draw here): the browser compresses them itself";
    return count;
}

}  // namespace daiagent

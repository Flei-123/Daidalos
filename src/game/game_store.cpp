// The script store as a whole, so a run can begin with the same contents again.
#include "game_state.hpp"

#include <cstdio>
#include <dirent.h>

namespace daigame {
namespace {

const char STORE_SUFFIX[] = ".sav";
const size_t STORE_SUFFIX_LENGTH = sizeof(STORE_SUFFIX) - 1;

std::vector<std::string> store_keys(const std::string &dir) {
    std::vector<std::string> keys;
    DIR *d = opendir(dir.c_str());
    if (!d) return keys;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.size() <= STORE_SUFFIX_LENGTH) continue;
        if (name.compare(name.size() - STORE_SUFFIX_LENGTH, STORE_SUFFIX_LENGTH, STORE_SUFFIX) != 0) continue;
        keys.push_back(name.substr(0, name.size() - STORE_SUFFIX_LENGTH));
    }
    closedir(d);
    return keys;
}

std::string store_file(const std::string &dir, const std::string &key) {
    return dir + "/" + key + STORE_SUFFIX;
}

}  // namespace

std::map<std::string, std::string> read_store(const std::string &dir) {
    std::map<std::string, std::string> values;
    for (const std::string &key : store_keys(dir)) {
        FILE *f = std::fopen(store_file(dir, key).c_str(), "rb");
        if (!f) continue;
        std::string value;
        char chunk[4096];
        for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) value.append(chunk, n);
        std::fclose(f);
        values[key] = value;
    }
    return values;
}

void write_store(const std::string &dir, const std::map<std::string, std::string> &values) {
    for (const std::string &key : store_keys(dir))
        if (!values.count(key)) std::remove(store_file(dir, key).c_str());
    for (const auto &entry : values) {
        FILE *f = std::fopen(store_file(dir, entry.first).c_str(), "wb");
        if (!f) { log("store: cannot restore '%s'", entry.first.c_str()); continue; }
        std::fwrite(entry.second.data(), 1, entry.second.size(), f);
        std::fclose(f);
    }
}

}  // namespace daigame

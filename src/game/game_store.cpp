// The store of behaviours: on disk, except for keys that live only as long as
// the run ("run-") or the scene ("scene-"); and the disk part as a whole, so a
// run can begin with the same contents again.
#include "game_state.hpp"

#include "dai_store_host.inl"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <set>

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

// A title as the name of a folder on any system; bytes outside ASCII as hex digits, so two titles stay two.
std::string folder_name(const std::string &title) {
    std::string name;
    for (const unsigned char c : title) {
        char hex[3];
        std::snprintf(hex, sizeof(hex), "%02x", c);
        if (c >= 0x80) name += hex;
        else name += std::isalnum(c) ? (char)std::tolower(c) : '-';
    }
    return name.empty() ? "game" : name;
}

const char RUN_PREFIX[] = "run-";
const char SCENE_PREFIX[] = "scene-";

bool starts_with(const char *key, const char *prefix) { return std::strncmp(key, prefix, std::strlen(prefix)) == 0; }

// Memory keys are rebuilt by a replay like every other piece of the run.
bool in_memory(const char *key) { return starts_with(key, RUN_PREFIX) || starts_with(key, SCENE_PREFIX); }

dai_store_dir g_store_dir;

// A key written every tick is a file written every tick: the disk decides the frame rate.
const int WRITES_A_SECOND = 20;
struct DiskWrites { uint64_t since = 0; int count = 0; };
std::map<std::string, DiskWrites> g_disk_writes;
std::set<std::string> g_chatty_keys;

void watch_disk_write(const std::string &key) {
    DiskWrites &writes = g_disk_writes[key];
    const uint64_t tick = run_tick();
    if (tick < writes.since || tick - writes.since > (uint64_t)boot().tick_hz) writes = DiskWrites{ tick, 0 };
    if (++writes.count <= WRITES_A_SECOND || !g_chatty_keys.insert(key).second) return;
    log("store: '%s' is written to the disk many times a second; '%s%s' stays in memory", key.c_str(), SCENE_PREFIX, key.c_str());
}

int store_read(const char *key, char *out, size_t cap, void *) {
    if (!in_memory(key)) return dai_store_dir_read(key, out, cap, &g_store_dir);
    const auto found = state().run.memory.find(key);
    if (found == state().run.memory.end()) return -1;
    std::memcpy(out, found->second.data(), std::min(cap, found->second.size()));
    return (int)found->second.size();
}

int store_write(const char *key, const char *value, size_t len, void *) {
    if (!in_memory(key)) {
        watch_disk_write(key);
        return dai_store_dir_write(key, value, len, &g_store_dir);
    }
    state().run.memory[key].assign(value, len);
    return 1;
}

int store_remove(const char *key, void *) {
    if (!in_memory(key)) return dai_store_dir_remove(key, &g_store_dir);
    return state().run.memory.erase(key) ? 1 : 0;
}

}  // namespace

std::string pick_save_dir(const Options &o, const std::string &title) {
    if (!o.save_dir.empty()) return o.save_dir;
    const char *env = std::getenv("DAI_SAVE_DIR");
    if (env && *env) return env;
    if (!o.project_dir.empty()) return o.project_dir + "/saves";
    // Two games lie in one folder of downloads; neither may go on with the save of the other.
    return (o.save_root.empty() ? "saves" : o.save_root) + "/" + folder_name(title);
}

void bind_store(dai_script *s) {
    g_store_dir.dir = state().save_dir;
    const dai_script_store_host host = { store_read, store_write, store_remove, nullptr };
    dai_script_bind_store(s, &host);
}

bool store_put(const std::string &key, const std::string &value) {
    return store_write(key.c_str(), value.data(), value.size(), nullptr) != 0;
}

std::string store_take(const std::string &key) {
    const auto values = read_store(state().save_dir);
    const auto found = values.find(key);
    return found == values.end() ? std::string() : found->second;
}

std::vector<std::string> take_chatty_keys() {
    const std::vector<std::string> keys(g_chatty_keys.begin(), g_chatty_keys.end());
    g_chatty_keys.clear();
    g_disk_writes.clear();
    return keys;
}

std::map<std::string, std::string> memory_across_scenes(const std::map<std::string, std::string> &memory) {
    std::map<std::string, std::string> kept;
    for (const auto &entry : memory)
        if (starts_with(entry.first.c_str(), RUN_PREFIX)) kept.insert(entry);
    return kept;
}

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

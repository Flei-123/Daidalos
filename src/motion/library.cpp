#include "store.hpp"

#include "../dai_cache_dir.hpp"
#include "../dai_json.hpp"
#include "../dai_json_write.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace daimotion {

namespace {

const int kLevelsUp = 4;

bool read_text_file(const std::string &path, std::string &out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char chunk[1 << 14];
    out.clear();
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) out.append(chunk, n);
    std::fclose(f);
    return true;
}

std::string program_folder() {
    char path[4096] = { 0 };
#ifdef _WIN32
    GetModuleFileNameA(nullptr, path, sizeof(path) - 1);
#else
    if (readlink("/proc/self/exe", path, sizeof(path) - 1) <= 0) return ".";
#endif
    const std::string s = path;
    return s.substr(0, s.find_last_of("/\\"));
}

std::string shipped_library() {
    if (const char *named = std::getenv("DAI_MOTION_DIR")) return named;
    for (std::string at : { program_folder(), std::string(".") })
        for (int i = 0; i < kLevelsUp; ++i, at += "/..") {
            std::string ignored;
            if (read_text_file(at + "/assets/motion/library.json", ignored)) return at + "/assets/motion";
        }
    return "";
}

std::vector<Entry> read_index(const std::string &folder) {
    std::vector<Entry> out;
    std::string text, error;
    daijson::Document doc;
    if (folder.empty() || !read_text_file(folder + "/library.json", text) ||
        !doc.parse(text.c_str(), text.size(), &error))
        return out;
    const daijson::Value *list = doc.root()->get("clips");
    for (size_t i = 0; list && i < list->size(); ++i) {
        const daijson::Value &c = *list->at(i);
        Entry e;
        e.name = c.str_at("name");
        e.words_en = c.str_at("en");
        e.words_de = c.str_at("de");
        e.source = c.str_at("source");
        e.license = c.str_at("license");
        e.text = c.str_at("text");
        e.duration = c.num_at("duration", 0);
        e.speed = c.num_at("speed", 0);
        const daijson::Value *loop = c.get("loop");
        e.loop = loop && loop->boolean;
        e.folder = folder;
        out.push_back(e);
    }
    return out;
}

/* One entry per line, so a change to the library reads as a diff. */
std::string index_text(const std::vector<Entry> &entries) {
    std::string out = "{ \"clips\": [\n";
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry &e = entries[i];
        daijson::Json c = daijson::Json::object();
        c.set("name", e.name).set("en", e.words_en).set("de", e.words_de).set("duration", e.duration)
         .set("loop", e.loop).set("speed", e.speed).set("source", e.source).set("license", e.license);
        if (!e.text.empty()) c.set("text", e.text);
        out += c.dump() + (i + 1 < entries.size() ? ",\n" : "\n");
    }
    return out + "] }\n";
}

void make_folders(const std::string &path) {
    for (size_t at = 1; at <= path.size(); ++at) {
        if (at < path.size() && path[at] != '/' && path[at] != '\\') continue;
        const std::string part = path.substr(0, at);
#ifdef _WIN32
        _mkdir(part.c_str());
#else
        mkdir(part.c_str(), 0755);
#endif
    }
}

} // namespace

std::string user_library() { return daicache::user_dir("motion"); }

std::vector<Entry> library() {
    std::vector<Entry> all = read_index(user_library());
    for (const Entry &e : read_index(shipped_library())) {
        const bool own = std::any_of(all.begin(), all.end(), [&](const Entry &o) { return o.name == e.name; });
        if (!own) all.push_back(e);
    }
    std::sort(all.begin(), all.end(), [](const Entry &a, const Entry &b) { return a.name < b.name; });
    return all;
}

bool load_by_name(const std::string &name, Motion &out, std::string *err) {
    for (const Entry &e : library())
        if (e.name == name) {
            if (!load_motion(e.folder + "/clips/" + name + ".dmc", out, err)) return false;
            out.name = name;
            return true;
        }
    *err = "no motion named '" + name + "' (motion.find lists them; library folder: " +
           (shipped_library().empty() ? "not found, set DAI_MOTION_DIR" : shipped_library()) + ")";
    return false;
}

bool add_to_library(const std::string &folder, const Motion &m, Entry entry, std::string *err) {
    if (entry.name.empty() || entry.name.find_first_of("/\\.") != std::string::npos) {
        *err = "a motion name has no dots or slashes";
        return false;
    }
    make_folders(folder + "/clips");
    if (!save_motion(folder + "/clips/" + entry.name + ".dmc", m, err)) return false;
    entry.duration = std::floor(m.duration() * 100 + 0.5) / 100;
    entry.speed = std::floor(m.speed() * 1000 + 0.5) / 1000;
    entry.loop = m.loop;
    std::vector<Entry> entries = read_index(folder);
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&](const Entry &e) { return e.name == entry.name; }), entries.end());
    entries.push_back(entry);
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.name < b.name; });
    const std::string text = index_text(entries);
    FILE *f = std::fopen((folder + "/library.json").c_str(), "wb");
    if (!f) { *err = "cannot write the index of " + folder; return false; }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) != 0 || !ok) { *err = "cannot write the index of " + folder; return false; }
    return true;
}

} // namespace daimotion

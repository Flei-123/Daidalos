// The game's words: the project's string tables out of the pack (dai_vfs, not the file system: a
// shipped game has no Assets/Strings on the player's disk) over the engine's own (dailoc).
#include "game_state.hpp"
#include "dai_loc.h"

#include <vector>

namespace daigame {
namespace {

const std::string FOLDER = "assets/Strings/", ENDING = ".daistr";

// The language of a project that never picked one: its first table, the same rule as the
// editor's preview.
std::string first_language() {
    const uint32_t STRIDE = DAI_VFS_PATH_MAX, count = dai_vfs_list(nullptr, 0, STRIDE);
    std::vector<char> paths((size_t)count * STRIDE);
    dai_vfs_list(paths.data(), count, STRIDE);
    for (uint32_t i = 0; i < count; ++i) {
        const std::string path = &paths[(size_t)i * STRIDE];
        const size_t ending = path.rfind(ENDING);
        if (path.compare(0, FOLDER.size(), FOLDER) == 0 && ending != std::string::npos &&
            ending + ENDING.size() == path.size()) return path.substr(FOLDER.size(), ending - FOLDER.size());
    }
    return "en";
}

std::string project_table(const std::string &language) {
    size_t n = 0;
    void *bytes = dai_vfs_read((FOLDER + language + ENDING).c_str(), &n);
    std::string out = bytes ? std::string((const char *)bytes, n) : std::string();
    if (bytes) dai_vfs_free(bytes);
    return out;
}

dailoc::Catalog &catalog() {
    static dailoc::Catalog words;
    return words;
}

}  // namespace

void load_strings(const std::string &language, const std::string &table) {
    const std::string chosen = language.empty() ? first_language() : language;
    const auto source = [&](const std::string &code) {
        return code == chosen && !table.empty() ? table : project_table(code);
    };
    catalog().load(chosen, source, [](const std::string &line) { log("%s", line.c_str()); });
    log("language: %s", chosen.c_str());
}

std::string translate(const std::string &text, const daiui::Value *args) { return catalog().text(text, args); }

std::string current_language() { return catalog().language(); }

void set_language(const std::string &language, const std::string &table) { load_strings(language, table); }

}  // namespace daigame

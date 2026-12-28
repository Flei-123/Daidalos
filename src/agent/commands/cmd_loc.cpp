// loc.* - are the project's words complete, and does every language fit the screens (docs/UI.md).
#include "dai_loc.h"

#include "../session.hpp"
#include "../sim_input.hpp"
#include "../text_file.hpp"

#include <algorithm>
#include <filesystem>

namespace daiagent {
namespace {

namespace fs = std::filesystem;

const std::string PSEUDO = "qps";
const int SIZES[][2] = { { 1280, 720 }, { 3840, 2160 }, { 3440, 1440 } };

std::vector<fs::path> files_below(const fs::path &root) {
    std::vector<fs::path> out;
    std::error_code failed;
    fs::recursive_directory_iterator it(root, failed), end;
    for (; !failed && it != end; it.increment(failed))
        if (it->is_regular_file(failed)) out.push_back(it->path());
    std::sort(out.begin(), out.end());
    return out;
}

bool is_source(const fs::path &file) {
    const std::string kind = file.extension().string();
    return kind == ".js" || kind == ".daidalos" || kind == ".daifilm";
}

Result read_project(const std::string &project, dailoc::CheckInput *input) {
    for (const fs::path &file : files_below(fs::path(project))) {
        std::string text;
        const std::string kind = file.extension().string();
        const bool audio = kind == ".json" && file.parent_path().filename() == "audio";
        if (kind != ".daistr" && !audio && !is_source(file)) continue;
        if (!read_text(file.string(), &text))
            return Result::fail(code::PROJECT, "cannot read " + file.string());
        if (audio) input->sound_banks += text;
        else if (is_source(file)) input->sources.push_back({ fs::relative(file, project).generic_string(), text });
        else {
            std::string error;
            const std::string language = file.stem().string();
            if (language != PSEUDO && !dailoc::parse_table(text, &input->tables[language], nullptr, &error))
                return Result::fail(code::CHECK_FAILED, file.string() + ": " + error);
        }
    }
    return Result();
}

Result project_input(const Args &args, SceneRef *ref, dailoc::CheckInput *input) {
    Result ready = resolve_scene(args, ref);
    if (ready.ok) ready = read_project(ref->project, input);
    if (ready.ok && input->tables.empty())
        return Result::fail(code::PROJECT, "no string tables in assets/Strings");
    return ready;
}

Json finding(const dailoc::Finding &f) {
    Json out = Json::object();
    out.set("kind", f.kind);
    if (!f.key.empty()) out.set("key", f.key);
    if (!f.language.empty()) out.set("language", f.language);
    if (!f.file.empty()) out.set("file", f.file).set("line", f.line);
    if (!f.detail.empty()) out.set("detail", f.detail);
    return out;
}

Result loc_check(const Args &args) {
    SceneRef ref;
    dailoc::CheckInput input;
    const Result ready = project_input(args, &ref, &input);
    if (!ready.ok) return ready;
    Json list = Json::array();
    const auto findings = dailoc::check(input);
    for (const dailoc::Finding &f : findings) list.push(finding(f));
    Json out = Json::object();
    out.set("findings", list).set("count", (int)findings.size());
    return Result::success(out);
}

// English as the base, every other language's keys on top so none is missing.
std::string pseudo_of(const dailoc::CheckInput &input) {
    dailoc::Words words;
    const auto english = input.tables.find("en");
    if (english != input.tables.end()) words = english->second;
    for (const auto &table : input.tables) words.insert(table.second.begin(), table.second.end());
    return dailoc::pseudo_table(words);
}

Result loc_pseudo(const Args &args) {
    SceneRef ref;
    dailoc::CheckInput input;
    const Result ready = project_input(args, &ref, &input);
    if (!ready.ok) return ready;
    const std::string path = ref.project + "/assets/Strings/" + PSEUDO + ".daistr";
    if (!write_text(path, pseudo_of(input))) return Result::fail(code::PROJECT, "cannot write " + path);
    Json out = Json::object();
    out.set("file", path).set("language", PSEUDO);
    return Result::success(out);
}

// What the menu on screen cuts off, at every size.
void menu_overflow(const std::string &language, const std::string &page, Json *out) {
    for (const auto &size : SIZES) {
        daigame::set_picture_size(size[0], size[1]);
        daigame::step();
        for (const daiui::Element &e : daigame::ui_elements()) {
            if (!e.clipped || !e.visible) continue;
            Json item = Json::object();
            item.set("language", language).set("page", page).set("id", e.id).set("text", e.text)
                .set("width", size[0]).set("height", size[1]);
            out->push(item);
        }
    }
}

// The title of kit.gameMenu and its settings page; a game without them has nothing to walk.
Result walk_menus(const SceneRef &ref, const std::string &language, const std::string &table, Json *out) {
    const Result begun = start_session(ref, 1, SIZES[0][0], SIZES[0][1], std::string(), true);
    if (!begun.ok) return begun;
    daigame::step();                    // the saved settings pick a language on the first tick
    daigame::set_language(language, table);
    menu_overflow(language, "title", out);
    std::string error;
    if (daigame::ui_click("settings", &error)) {
        daigame::step();
        menu_overflow(language, "settings", out);
    }
    return Result();
}

void report_texts(const std::string &language, const dailoc::Words &words, Json *overflow, Json *glyphs) {
    std::vector<std::pair<std::string, std::string>> texts;
    for (const auto &entry : words) {
        const std::string &key = entry.first;
        const bool sound = key.size() > 6 && key.compare(key.size() - 6, 6, ".sound") == 0;
        if (!sound) texts.emplace_back(key, entry.second);
    }
    for (const auto &size : SIZES)
        for (const std::string &key : daigame::ui_fit_texts(texts, size[0], size[1])) {
            Json item = Json::object();
            item.set("language", language).set("page", "subtitle").set("id", key)
                .set("width", size[0]).set("height", size[1]);
            overflow->push(item);
        }
    for (const auto &entry : texts) {
        const std::string missing = daigame::ui_missing_glyphs(entry.second);
        if (missing.empty()) continue;
        Json item = Json::object();
        item.set("language", language).set("key", entry.first).set("characters", missing);
        glyphs->push(item);
    }
}

Result loc_fit(const Args &args) {
    SceneRef ref;
    dailoc::CheckInput input;
    const Result ready = project_input(args, &ref, &input);
    if (!ready.ok) return ready;
    const std::string pseudo = pseudo_of(input);
    std::string error;
    dailoc::Words pseudo_words;
    if (!dailoc::parse_table(pseudo, &pseudo_words, nullptr, &error))
        return Result::fail(code::CHECK_FAILED, "pseudo table: " + error);
    auto tables = input.tables;
    tables[PSEUDO] = pseudo_words;

    Json overflow = Json::array(), glyphs = Json::array(), languages = Json::array();
    for (const auto &table : tables) {
        const Result walked = walk_menus(ref, table.first, table.first == PSEUDO ? pseudo : "", &overflow);
        if (!walked.ok) return walked;
        report_texts(table.first, table.second, &overflow, &glyphs);
        languages.push(table.first);
    }
    stop_session();
    Json out = Json::object();
    out.set("languages", languages).set("overflow", overflow).set("missing_glyphs", glyphs)
       .set("errors", new_errors());
    return Result::success(out);
}

void register_loc_commands() {
    const std::vector<Param> project = {
        { "project", STRING, false, "project directory (default: DAI_PROJECT)" } };
    add_command({ "loc.check", "Missing, unused and hardcoded texts, unequal placeholders, plural forms, recordings.",
                  project, loc_check });
    add_command({ "loc.pseudo", "Writes the pseudo language qps: accented and 35 % longer texts.",
                  project, loc_pseudo, true });
    add_command({ "loc.fit", "Every language through menus and subtitles: what is cut off or lacks a character.",
                  join_params(project, { { "scene", STRING, false, "scene with the menus" } }), loc_fit, true });
}

DAI_COMMAND_MODULE(register_loc_commands)

}  // namespace
}  // namespace daiagent

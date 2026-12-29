#include "licences.hpp"

#include "answer.hpp"

#include "../dai_file.hpp"

#include <algorithm>
#include <filesystem>

namespace daiasset {

namespace {

namespace fs = std::filesystem;

const struct { const char *key; std::string Entry::*text; } TEXTS[] = {
    { "source", &Entry::source },   { "id", &Entry::id },           { "name", &Entry::name },
    { "authors", &Entry::authors }, { "licence", &Entry::licence }, { "licence_url", &Entry::licence_url },
    { "page", &Entry::page },
};

/* A file name of ours: no folders in it, whatever the list says. */
bool plain_name(const std::string &name) {
    return !name.empty() && name[0] != '.' && name.find_first_of("/\\:") == std::string::npos;
}

bool read_entry(const daijson::Value *v, Entry *e) {
    for (const auto &t : TEXTS) e->*t.text = v->str_at(t.key);
    e->resolution_k = v->int_at("resolution_k", 2);
    e->tile_m = v->num_at("tile_m", 0);
    e->relief_m = v->num_at("relief_m", 0);
    e->triangles = (size_t)v->num_at("triangles", (double)DEFAULT_TRIANGLES);
    const daijson::Value *graph = v->get("graph"), *files = v->get("files");
    e->graph = graph && graph->boolean;
    for (size_t i = 0; files && i < files->size(); ++i) e->files.push_back(files->at(i)->string());
    return id_is_valid(e->source) && id_is_valid(e->id) && kind_from(v->str_at("kind"), &e->kind) &&
           std::all_of(e->files.begin(), e->files.end(), plain_name);
}

} // namespace

daijson::Json entry_json(const Entry &e) {
    daijson::Json out = daijson::Json::object(), files = daijson::Json::array();
    for (const auto &t : TEXTS) out.set(t.key, e.*t.text);
    for (const std::string &file : e.files) files.push(file);
    out.set("kind", kind_name(e.kind)).set("resolution_k", e.resolution_k);
    if (e.kind == Kind::SURFACE) out.set("tile_m", e.tile_m).set("relief_m", e.relief_m).set("graph", e.graph);
    if (e.kind == Kind::MODEL) out.set("triangles", e.triangles);
    return out.set("files", files);
}

bool Licences::load(std::string *why) {
    entries_.clear();
    std::error_code ignored;
    if (!fs::exists(path(), ignored)) return true;
    Bytes text;
    daijson::Document doc;
    std::string error;
    if (!daifile::read(path().c_str(), &text)) return fail(why, "cannot read " + path());
    if (!doc.parse((const char *)text.data(), text.size(), &error)) return fail(why, path() + ": " + error);
    const daijson::Value *list = doc.root()->get("assets");
    for (size_t i = 0; list && i < list->size(); ++i) {
        Entry e;
        if (!read_entry(list->at(i), &e)) return fail(why, path() + ": entry " + std::to_string(i + 1) + " is damaged");
        entries_.push_back(e);
    }
    return true;
}

bool Licences::save(std::string *why) const {
    /* one asset per line, so the file diffs and merges */
    std::string text = "{ \"assets\": [\n";
    for (size_t i = 0; i < entries_.size(); ++i)
        text += "  " + entry_json(entries_[i]).dump() + (i + 1 < entries_.size() ? ",\n" : "\n");
    text += "] }\n";
    std::error_code reported_below;
    fs::create_directories(assets_ + "library", reported_below);
    if (daifile::write(path().c_str(), text.data(), text.size())) return true;
    return fail(why, "cannot write " + path());
}

const Entry *Licences::find(const std::string &source, const std::string &id) const {
    for (const Entry &e : entries_) if (e.source == source && e.id == id) return &e;
    return nullptr;
}

void Licences::put(const Entry &entry) {
    for (Entry &e : entries_) if (e.source == entry.source && e.id == entry.id) { e = entry; return; }
    entries_.push_back(entry);
    std::sort(entries_.begin(), entries_.end(), [](const Entry &a, const Entry &b) {
        return a.source != b.source ? a.source < b.source : a.id < b.id;
    });
}

std::vector<std::string> Licences::missing(const Entry &entry) const {
    std::vector<std::string> gone;
    std::error_code ignored;
    for (const std::string &file : entry.files)
        if (!fs::is_regular_file(folder(entry) + "/" + file, ignored)) gone.push_back(file);
    return gone;
}

std::vector<std::string> Licences::unlisted() const {
    std::vector<std::string> found;
    std::error_code failed;
    for (fs::directory_iterator source(assets_ + "library", failed), end; !failed && source != end; source.increment(failed)) {
        std::error_code inner;
        for (fs::directory_iterator asset(source->path(), inner); !inner && asset != end; asset.increment(inner)) {
            const std::string from = source->path().filename().string(), id = asset->path().filename().string();
            if (!find(from, id)) found.push_back("library/" + from + "/" + id);
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

} // namespace daiasset

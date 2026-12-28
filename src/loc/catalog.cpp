#include "dai_loc.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace dailoc {
namespace {

const char *const ENGLISH =
#include "words/en.daistr.inl"
;
const char *const GERMAN =
#include "words/de.daistr.inl"
;

std::string shown(const daiui::Value &v) {
    if (v.type == daiui::Value::STRING) return v.text;
    if (v.type == daiui::Value::BOOL) return v.boolean ? "true" : "false";
    if (v.type != daiui::Value::NUMBER) return std::string();
    char out[32];
    std::snprintf(out, sizeof(out), "%.10g", v.number);
    return out;
}

void fill(std::string &words, const daiui::Value &args) {
    for (const auto &arg : args.map) {
        const std::string hole = "{" + arg.first + "}", with = shown(arg.second);
        for (size_t at = words.find(hole); at != std::string::npos; at = words.find(hole, at + with.size()))
            words.replace(at, hole.size(), with);
    }
}

const daiui::Value *count_of(const daiui::Value *args) {
    if (!args || args->type != daiui::Value::MAP) return nullptr;
    for (const auto &arg : args->map)
        if (arg.first == "count" && arg.second.type == daiui::Value::NUMBER) return &arg.second;
    return nullptr;
}

}  // namespace

const char *builtin_table(const std::string &language) {
    return language == "en" ? ENGLISH : language == "de" ? GERMAN : nullptr;
}

std::vector<std::string> fallback_chain(const std::string &language) {
    std::vector<std::string> chain;
    std::string l = language;
    while (!l.empty()) {
        chain.push_back(l);
        const size_t dash = l.rfind('-');
        l = dash == std::string::npos ? std::string() : l.substr(0, dash);
    }
    if (chain.empty() || chain.back() != "en") chain.push_back("en");
    return chain;
}

bool parse_table(const std::string &text, Words *out, std::string *language, std::string *error) {
    std::unique_ptr<dai_strings, void (*)(dai_strings *)> table(dai_strings_create(), dai_strings_destroy);
    char why[256] = { 0 };
    if (dai_strings_parse(table.get(), text.data(), text.size(), why, sizeof(why)) != DAI_OK) {
        if (error) *error = why;
        return false;
    }
    std::vector<const char *> keys(dai_strings_count(table.get()));
    dai_strings_keys(table.get(), keys.data(), (uint32_t)keys.size());
    out->clear();
    for (const char *key : keys) (*out)[key] = dai_strings_get(table.get(), key);
    if (language) *language = dai_strings_lang(table.get());
    return true;
}

void Catalog::load(const std::string &language, const Reader &project,
                   const std::function<void(const std::string &)> &log) {
    tables_.clear();
    language_ = language;
    missing_.clear();
    log_ = log;
    const std::vector<std::string> chain = fallback_chain(language);
    auto add = [&](const std::string &code, const std::string &bytes) {
        Table table{ code, {} };
        std::string error;
        if (!parse_table(bytes, &table.words, nullptr, &error)) log_("string table " + code + ": " + error);
        else tables_.push_back(std::move(table));
    };
    for (const std::string &code : chain) {
        const std::string bytes = project ? project(code) : std::string();
        if (!bytes.empty()) add(code, bytes);
    }
    for (const std::string &code : chain)
        if (builtin_table(code)) add(code, builtin_table(code));
}

const std::string *Catalog::find(const std::string &key) const {
    for (const Table &table : tables_) {
        const auto found = table.words.find(key);
        if (found != table.words.end()) return &found->second;
    }
    return nullptr;
}

std::string Catalog::text(const std::string &text, const daiui::Value *args) const {
    if (text.empty() || text[0] != '@') return text;
    const std::string key = text.substr(1);
    const std::string *words = nullptr;
    if (const daiui::Value *count = count_of(args)) {
        // the form follows the language of the table that answers, not the one asked for
        for (const Table &table : tables_) {
            auto form = table.words.find(key + "." + plural_category(table.language, count->number));
            if (form == table.words.end()) form = table.words.find(key + ".other");
            if (form != table.words.end()) { words = &form->second; break; }
            if (table.words.count(key)) break;
        }
    }
    if (!words) words = find(key);
    if (!words) {
        if (missing_.insert(key).second && log_) log_("missing text: " + key);
        return key;
    }
    std::string out = *words;
    if (args) fill(out, *args);
    return out;
}

}  // namespace dailoc

#include "credits.hpp"

#include "archive.hpp"
#include "../assetlib/licences.hpp"
#include "dai_project.h"

#include <filesystem>

namespace daihuman {

namespace {

namespace fs = std::filesystem;

/* The folder above the nearest "assets", "" where there is none. */
std::string project_of(const std::string &model) {
    std::error_code failed;
    fs::path at = fs::absolute(fs::u8path(model), failed).lexically_normal().parent_path();
    for (; !failed && at.has_relative_path(); at = at.parent_path())
        if (at.filename() == "assets" && fs::exists(at.parent_path() / DAI_PROJECT_MARKER, failed)) return at.parent_path().u8string();
    return "";
}

/* No files: the archives stay in the user's cache, the model has what it needs. */
daiasset::Entry entry_of(const Published &from) {
    daiasset::Entry e;
    e.source = "makehuman";
    e.id = from.name;
    e.name = from.title;
    e.authors = from.authors;
    e.licence = "CC0-1.0";
    e.licence_url = "https://creativecommons.org/publicdomain/zero/1.0/";
    e.page = from.url;
    e.kind = daiasset::Kind::MODEL;
    return e;
}

} // namespace

bool credit(const std::vector<std::string> &archives, const std::string &model, std::string *err) {
    const std::string project = archives.empty() ? "" : project_of(model);
    if (project.empty()) return true;
    daiasset::Licences licences(project);
    if (!licences.load(err)) return false;
    for (const std::string &name : archives)
        if (const Published *from = find_published(name)) licences.put(entry_of(*from));
    return licences.save(err);
}

} // namespace daihuman

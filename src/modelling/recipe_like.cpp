#include "recipe_like.hpp"

#include <fstream>
#include <iterator>

namespace daimodel {

namespace {

const int kMostSteps = 8;      /* a recipe like itself would never end */

/* A part's own shape replaces the other's shapes and the other way round. */
void take_missing(Json &part, const Json &from) {
    const bool shaped = part.get("shape") || part.get("shapes");
    for (const daijson::Member &m : from.members)
        if (!part.get(m.key.c_str()) && !(shaped && (m.key == "shape" || m.key == "shapes"))) part.members.push_back(m);
}

Json *keep_copy(const Json &value, RecipeSources &keep) {
    keep.merged.emplace_back(new Json(value));
    return keep.merged.back().get();
}

void set(Json &object, const char *key, Json *value) {
    for (daijson::Member &m : object.members)
        if (m.key == key) { m.value = value; return; }
    object.members.push_back({ key, value });
}

Json *merged_materials(const Json &base, const Json &own, RecipeSources &keep) {
    Json *out = keep_copy(base, keep);
    for (const daijson::Member &m : own.members) set(*out, m.key.c_str(), m.value);
    return out;
}

Json *merged_parts(const Json &base, const Json &own, RecipeSources &keep) {
    Json *out = keep_copy(base, keep);
    for (Json *part : own.items) {
        Json *same = nullptr;
        for (Json *&other : out->items) {
            if (text(*part, "name") != text(*other, "name")) continue;
            same = keep_copy(*part, keep);
            take_missing(*same, *other);
            other = same;
            break;
        }
        if (!same) out->items.push_back(part);
    }
    return out;
}

const Json *read_beside(const std::string &name, const std::string &base_dir, RecipeSources &keep, std::string *err) {
    if (name.find('/') != std::string::npos) {
        fail(err, "a recipe's \"like\" names a file beside it, not \"" + name + "\"");
        return nullptr;
    }
    std::ifstream file(base_dir.empty() ? name : base_dir + "/" + name);
    if (!file) { fail(err, "like: cannot read " + name); return nullptr; }
    const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    keep.files.emplace_back(new daijson::Document);
    std::string why;
    if (!keep.files.back()->parse(content.c_str(), content.size(), &why)) { fail(err, name + ": " + why); return nullptr; }
    return keep.files.back()->root();
}

const Json *merged(const Json &base, const Json &own, RecipeSources &keep) {
    Json *out = keep_copy(base, keep);
    for (const daijson::Member &m : own.members) {
        const Json *before = out->get(m.key.c_str());
        Json *value = m.value;
        if (before && m.key == "materials") value = merged_materials(*before, *value, keep);
        if (before && m.key == "parts") value = merged_parts(*before, *value, keep);
        if (m.key != "like") set(*out, m.key.c_str(), value);
    }
    return out;
}

} // namespace

bool complete_recipe(const Json **root, const std::string &base_dir, RecipeSources &keep, std::string *err) {
    std::vector<const Json *> chain{ *root };
    while (chain.back()->type == Json::OBJECT && chain.back()->get("like")) {
        if (chain.size() > kMostSteps) return fail(err, "\"like\" goes from recipe to recipe without an end");
        const Json *base = read_beside(text(*chain.back(), "like"), base_dir, keep, err);
        if (!base) return false;
        if (base->type != Json::OBJECT) return fail(err, "a recipe is a JSON object");
        chain.push_back(base);
    }
    const Json *whole = chain.back();
    for (size_t i = chain.size() - 1; i-- > 0;) whole = merged(*whole, *chain[i], keep);
    *root = whole;
    return true;
}

bool complete_part(const Json &parts, size_t index, Json &out, std::string *err) {
    out = *parts.at(index);
    const std::string like = text(out, "like");
    if (like.empty()) return true;
    for (size_t i = 0; i < index; ++i) {
        if (text(*parts.at(i), "name") != like) continue;
        Json base;
        if (!complete_part(parts, i, base, err)) return false;
        take_missing(out, base);
        return true;
    }
    return fail(err, "part " + text(out, "name") + ": no earlier part is named " + like);
}

} // namespace daimodel

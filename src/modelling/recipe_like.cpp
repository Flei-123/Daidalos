#include "recipe_like.hpp"

#include <algorithm>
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

/* A relative of a person: other sliders one by one, everything else as a whole. */
Json *merged_person(const Json &base, const Json &own, RecipeSources &keep) {
    Json *out = keep_copy(base, keep);
    for (const daijson::Member &m : own.members) {
        const Json *before = base.get(m.key.c_str());
        const bool sliders = before && before->type == Json::OBJECT && m.value->type == Json::OBJECT &&
                             (m.key == "face" || m.key == "body" || m.key == "creature");
        set(*out, m.key.c_str(), sliders ? merged_materials(*before, *m.value, keep) : m.value);
    }
    return out;
}

/* One that is there already takes over what the variant does not say, unless it
 * is to be like that of another recipe. */
Json *merged_growths(const Json &base, const Json &own, RecipeSources &keep) {
    Json *out = keep_copy(base, keep);
    for (const daijson::Member &m : own.members) {
        Json *value = m.value;
        const Json *before = base.get(m.key.c_str());
        if (before && !value->get("like")) {
            value = keep_copy(*value, keep);
            take_missing(*value, *before);
        }
        set(*out, m.key.c_str(), value);
    }
    return out;
}

/* Parts and joints alike: matched by name, new ones at the end. */
Json *merged_by_name(const Json &base, const Json &own, RecipeSources &keep) {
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

/* Takes the parts out that a variant does not want. */
bool leave_out(const Json *names, Json &parts, std::string *err) {
    for (size_t i = 0; names && i < names->size(); ++i) {
        const std::string &name = names->at(i)->string();
        const auto gone = std::remove_if(parts.items.begin(), parts.items.end(),
                                         [&](const Json *part) { return text(*part, "name") == name; });
        if (gone == parts.items.end()) return fail(err, "without: no part is named " + name);
        parts.items.erase(gone, parts.items.end());
    }
    return true;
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

const Json *merged(const Json &base, const Json &own, RecipeSources &keep, std::string *err) {
    Json *out = keep_copy(base, keep);
    for (const daijson::Member &m : own.members) {
        const Json *before = out->get(m.key.c_str());
        Json *value = m.value;
        if (before && m.key == "materials") value = merged_materials(*before, *value, keep);
        if (before && m.key == "growths") value = merged_growths(*before, *value, keep);
        if (before && (m.key == "parts" || m.key == "skeleton")) value = merged_by_name(*before, *value, keep);
        if (before && m.key == "human") value = merged_person(*before, *value, keep);
        if (m.key != "like" && m.key != "without") set(*out, m.key.c_str(), value);
    }
    if (!own.get("without") || !out->get("parts")) return out;
    Json *kept = keep_copy(*out->get("parts"), keep);
    if (!leave_out(own.get("without"), *kept, err)) return nullptr;
    set(*out, "parts", kept);
    return out;
}

bool complete(const Json **root, const std::string &base_dir, RecipeSources &keep, int steps, std::string *err);

/* Growths with a "like" of their own: the wood another recipe has by that name. */
bool fetch_growths(const Json **root, const std::string &base_dir, RecipeSources &keep, int steps, std::string *err) {
    const Json *growths = (*root)->get("growths");
    Json *out = nullptr;
    for (size_t i = 0; growths && i < growths->members.size(); ++i) {
        const daijson::Member &m = growths->members[i];
        if (!m.value->get("like")) continue;
        const std::string file = text(*m.value, "like");
        const Json *other = read_beside(file, base_dir, keep, err);
        if (!other || !complete(&other, base_dir, keep, steps, err)) return false;
        const Json *theirs = other->get("growths") ? other->get("growths")->get(m.key.c_str()) : nullptr;
        if (!theirs) return fail(err, file + " has no growth named " + m.key);
        if (!out) out = keep_copy(*growths, keep);
        Json *grown = keep_copy(*m.value, keep);
        take_missing(*grown, *theirs);
        set(*out, m.key.c_str(), grown);
    }
    if (!out) return true;
    Json *whole = keep_copy(**root, keep);
    set(*whole, "growths", out);
    *root = whole;
    return true;
}

bool complete(const Json **root, const std::string &base_dir, RecipeSources &keep, int steps, std::string *err) {
    std::vector<const Json *> chain{ *root };
    for (;; ++steps) {
        if (steps > kMostSteps) return fail(err, "\"like\" goes from recipe to recipe without an end");
        if (chain.back()->type != Json::OBJECT || !chain.back()->get("like")) break;
        const Json *base = read_beside(text(*chain.back(), "like"), base_dir, keep, err);
        if (!base) return false;
        if (base->type != Json::OBJECT) return fail(err, "a recipe is a JSON object");
        chain.push_back(base);
    }
    const Json *whole = chain.back();
    for (size_t i = chain.size() - 1; i-- > 0;) {
        whole = merged(*whole, *chain[i], keep, err);
        if (!whole) return false;
    }
    *root = whole;
    return fetch_growths(root, base_dir, keep, steps + 1, err);
}

} // namespace

bool complete_recipe(const Json **root, const std::string &base_dir, RecipeSources &keep, std::string *err) {
    return complete(root, base_dir, keep, 0, err);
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

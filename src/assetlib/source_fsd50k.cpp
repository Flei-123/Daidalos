// FSD50K: clips from freesound.org, each under the licence its uploader chose.
// Only the CC0 ones are offered. Index and clips come from a copy pinned to one
// commit, so an id gives the same bytes every time.
#include "answer.hpp"

#include <cctype>

namespace daiasset {

namespace {

const std::string HOME =
    "https://huggingface.co/datasets/Fhrozen/FSD50k/resolve/ccf1acaff12f3f4a4c10052dddafbb6d22152c9b/";
const char *const SPLITS[] = { "dev", "eval" };

std::string lower(std::string text) {
    for (char &c : text) c = (char)std::tolower((unsigned char)c);
    return text;
}

bool is_free(const daijson::Value &about) {
    return std::string(about.str_at("license")).find("publicdomain/zero") != std::string::npos;
}

bool fetch_index(const Fetch &fetch, const char *split, daijson::Document *index, std::string *why) {
    return fetch_json(fetch, HOME + "metadata/" + split + "_clips_info_FSD50K.json", index, why);
}

std::vector<std::string> words_of(const std::string &text) {
    std::vector<std::string> words;
    std::string word;
    for (const char c : lower(text) + " ") {
        if (!std::isspace((unsigned char)c)) word += c;
        else if (!word.empty()) { words.push_back(word); word.clear(); }
    }
    return words;
}

bool has_all(const std::string &text, const std::vector<std::string> &words) {
    for (const std::string &word : words)
        if (text.find(word) == std::string::npos) return false;
    return true;
}

std::string label_of(const daijson::Value &about) {
    std::string text = about.str_at("title");
    const daijson::Value *tags = about.get("tags");
    for (size_t i = 0; tags && i < tags->size(); ++i) text += std::string(" ") + tags->at(i)->string();
    return lower(text);
}

/* A word in the title or the tags says more than one somewhere in the description,
 * so those clips come first. */
bool search(Kind, const std::string &words, size_t limit, const Fetch &fetch, std::vector<Hit> *hits, std::string *why) {
    const std::vector<std::string> wanted = words_of(words);
    std::vector<Hit> described;
    for (const char *split : SPLITS) {
        daijson::Document index;
        if (!fetch_index(fetch, split, &index, why)) return false;
        for (const daijson::Member &clip : index.root()->members) {
            if (hits->size() >= limit) return true;
            if (!is_free(*clip.value) || !id_is_valid(clip.key)) continue;
            const std::string label = label_of(*clip.value);
            const Hit hit = { clip.key, clip.value->str_at("title", clip.key.c_str()) };
            if (has_all(label, wanted)) hits->push_back(hit);
            else if (described.size() < limit && has_all(label + " " + lower(clip.value->str_at("description")), wanted))
                described.push_back(hit);
        }
    }
    for (const Hit &hit : described)
        if (hits->size() < limit) hits->push_back(hit);
    return true;
}

bool download(const Request &request, const Fetch &fetch, Asset *asset, std::string *why) {
    for (const char *split : SPLITS) {
        daijson::Document index;
        if (!fetch_index(fetch, split, &index, why)) return false;
        const daijson::Value *about = index.root()->get(request.id.c_str());
        if (!about) continue;
        if (!is_free(*about)) return fail(why, "clip " + request.id + " is not CC0");
        Bytes clip;
        if (!fetch_file(fetch, HOME + "clips/" + split + "/" + request.id + ".wav", HOME, &clip, why)) return false;
        asset->id = request.id;
        asset->name = about->str_at("title", request.id.c_str());
        asset->authors = about->str_at("uploader", "unknown");
        asset->page = "https://freesound.org/s/" + request.id + "/";
        asset->kind = Kind::SOUND;
        asset->maps.push_back({ Role::SOUND, std::move(clip) });
        return true;
    }
    return fail(why, "FSD50K has no clip " + request.id);
}

} // namespace

const Source FSD50K = { "fsd50k", "FSD50K (CC0 clips from Freesound)", "https://zenodo.org/records/4060432", "CC0-1.0",
                        "https://creativecommons.org/publicdomain/zero/1.0/", offer(Kind::SOUND), search, download };

} // namespace daiasset

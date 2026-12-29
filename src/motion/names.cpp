#include "names.hpp"

#include "joints.hpp"

#include <algorithm>
#include <cctype>

namespace daimotion {

namespace {

struct Alias { const char *house; const char *foreign; };   /* foreign: normalised, side removed */

/* Order matters inside one house joint: the first that is present wins. */
const Alias kAliases[] = {
    { "hips", "hips" },           { "hips", "pelvis" },           { "hips", "hip" },
    { "jaw", "jaw" },             { "head", "head" },             { "eye", "eye" },
    { "shoulder", "upperarm" },   { "shoulder", "uparm" },        { "shoulder", "arm" },
    { "shoulder", "upperarm01" }, { "shoulder", "shoulder" },
    { "clavicle", "clavicle" },   { "clavicle", "collar" },       { "clavicle", "shoulder" },
    { "elbow", "forearm" },       { "elbow", "lowerarm" },        { "elbow", "lowerarm01" },
    { "elbow", "elbow" },         { "wrist", "wrist" },           { "wrist", "hand" },
    { "thigh", "thigh" },         { "thigh", "upleg" },           { "thigh", "upperleg" },
    { "thigh", "upperleg01" },
    /* SOMA calls the thigh "Leg" and has a "Shin"; Mixamo's "Leg" is the shin,
     * but its "UpLeg" above has taken the thigh before this line is reached. */
    { "thigh", "leg" },
    { "knee", "knee" },           { "knee", "calf" },             { "knee", "shin" },
    { "knee", "lowerleg" },       { "knee", "lowerleg01" },       { "knee", "leg" },
    { "ankle", "ankle" },         { "ankle", "foot" },
    { "toe", "toe" },             { "toe", "toebase" },           { "toe", "toes" },
    { "toe", "ball" },            { "toe", "toe11" },
    { "thumb1", "thumb1" },       { "thumb1", "handthumb1" },     { "thumb1", "thumb01" },
    { "thumb1", "thumbmetacarpal" }, { "thumb1", "finger11" },
    { "thumb2", "thumb2" },       { "thumb2", "handthumb2" },     { "thumb2", "thumb02" },
    { "thumb2", "thumbproximal" }, { "thumb2", "finger12" },
    { "thumb3", "thumb3" },       { "thumb3", "handthumb3" },     { "thumb3", "thumb03" },
    { "thumb3", "thumbdistal" },  { "thumb3", "finger13" },
};

/* The four other fingers follow one pattern. SOMA counts four bones, its first
 * sits in the palm, so its 2..4 are the house 1..3. */
struct Finger { const char *house, *soma, *makehuman; };
const Finger kFingers[] = { { "index", "index", "finger2" }, { "middle", "middle", "finger3" },
                            { "ring", "ring", "finger4" },   { "little", "pinky", "finger5" } };
const char *const kSegments[] = { "proximal", "intermediate", "distal" };

struct Parsed { std::string base; int side = 0; /* 1 left, -1 right */ };

std::string lower_alnum(const std::string &s) {
    std::string out;
    for (unsigned char c : s)
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
    return out;
}

Parsed parse(std::string name) {
    const size_t colon = name.rfind(':');
    if (colon != std::string::npos) name = name.substr(colon + 1);
    Parsed p;
    const auto ends = [&](const char *s) { return name.size() > 2 && name.compare(name.size() - 2, 2, s) == 0; };
    if (ends("_l") || ends(".l") || ends("_L") || ends(".L")) p.side = 1;
    if (ends("_r") || ends(".r") || ends("_R") || ends(".R")) p.side = -1;
    if (p.side) name.resize(name.size() - 2);
    std::string flat = lower_alnum(name);
    if (!p.side && flat.compare(0, 4, "left") == 0) { p.side = 1; flat = flat.substr(4); }
    if (!p.side && flat.compare(0, 5, "right") == 0) { p.side = -1; flat = flat.substr(5); }
    p.base = flat;
    return p;
}

int find_base(const std::vector<Parsed> &all, const std::string &base, int side) {
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].side == side && all[i].base == base) return static_cast<int>(i);
    return -1;
}

void map_alias(const std::vector<Parsed> &all, const Alias &a, int side, NameMap &out, std::vector<bool> &used) {
    const std::string house = std::string(a.house) + (side > 0 ? "_l" : side < 0 ? "_r" : "");
    const int joint = house_index(house);
    if (joint < 0 || out.node_of[joint] >= 0) return;
    const int node = find_base(all, a.foreign, side);
    if (node < 0 || used[node]) return;
    out.node_of[joint] = node;
    used[node] = true;
}

std::vector<std::string> finger_names(const Finger &f, int segment, bool soma) {
    const std::string n = std::to_string(segment), zero = "0" + n;
    const std::string soma_n = std::to_string(soma ? segment + 1 : segment);
    std::vector<std::string> out = { std::string("hand") + f.soma + soma_n, std::string(f.house) + n,
                                     std::string(f.house) + zero, std::string(f.soma) + zero,
                                     std::string(f.house) + kSegments[segment - 1],
                                     std::string(f.soma) + kSegments[segment - 1],
                                     std::string(f.makehuman) + n };
    return out;
}

void map_fingers(const std::vector<Parsed> &all, int side, NameMap &out, std::vector<bool> &used) {
    for (const Finger &f : kFingers) {
        /* Mixamo also has a fourth bone, but only SOMA names an "End" after it. */
        const bool soma = find_base(all, std::string("hand") + f.soma + "end", side) >= 0;
        for (int segment = 1; segment <= 3; ++segment) {
            const std::string house = f.house + std::to_string(segment);
            for (const std::string &name : finger_names(f, segment, soma))
                map_alias(all, { house.c_str(), name.c_str() }, side, out, used);
        }
    }
}

int depth(const std::vector<int> &parents, int node) {
    int d = 0;
    for (; parents[node] >= 0 && d < 512; node = parents[node]) ++d;
    return d;
}

/* Spines and necks come with any number of bones: take them from the hips up. */
std::vector<int> chain(const std::vector<Parsed> &all, const std::vector<int> &parents, const char *const *bases,
                       size_t count) {
    std::vector<int> found;
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string stem = all[i].base.substr(0, all[i].base.find_first_of("0123456789"));
        for (size_t k = 0; k < count && !all[i].side; ++k)
            if (stem == bases[k]) { found.push_back(static_cast<int>(i)); break; }
    }
    std::stable_sort(found.begin(), found.end(),
                     [&](int a, int b) { return depth(parents, a) < depth(parents, b); });
    return found;
}

void map_spine(const std::vector<Parsed> &all, const std::vector<int> &parents, NameMap &out, std::vector<bool> &used) {
    static const char *const kSpine[] = { "spine", "chest", "upperchest", "lowerback" };
    static const char *const kNeck[] = { "neck" };
    const auto take = [&](const char *house, int node) { out.node_of[house_index(house)] = node; used[node] = true; };
    const std::vector<int> spine = chain(all, parents, kSpine, 4);
    if (!spine.empty()) take("spine", spine.front());
    if (spine.size() == 2) take("chest", spine.back());
    if (spine.size() > 2) { take("chest", spine[spine.size() / 2]); take("upper_chest", spine.back()); }
    const std::vector<int> neck = chain(all, parents, kNeck, 1);
    if (!neck.empty()) take("neck", neck.front());
    for (int node : spine) used[node] = true;
    for (int node : neck) used[node] = true;
}

} // namespace

NameMap map_names(const std::vector<std::string> &names, const std::vector<int> &parents) {
    std::vector<Parsed> all;
    for (const std::string &n : names) all.push_back(parse(n));
    NameMap out;
    out.node_of.assign(house_joints().size(), -1);
    std::vector<bool> used(names.size(), false);
    map_spine(all, parents, out, used);
    for (const Alias &a : kAliases)
        for (int side : { 0, 1, -1 }) map_alias(all, a, side, out, used);
    for (int side : { 1, -1 }) map_fingers(all, side, out, used);
    for (size_t i = 0; i < names.size(); ++i)
        if (!used[i]) out.unused.push_back(names[i]);
    return out;
}

std::string missing_joints(const NameMap &map) {
    static const char *const kRequired[] = { "hips",       "spine",   "head",    "shoulder_l", "shoulder_r",
                                             "elbow_l",    "elbow_r", "wrist_l", "wrist_r",    "thigh_l",
                                             "thigh_r",    "knee_l",  "knee_r",  "ankle_l",    "ankle_r" };
    std::string out;
    for (const char *name : kRequired)
        if (map.node_of[house_index(name)] < 0) out += (out.empty() ? "" : ", ") + std::string(name);
    return out;
}

} // namespace daimotion

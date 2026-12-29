#include "joints.hpp"

namespace daimotion {

namespace {

struct Row { const char *name, *parent; };

const Row kMiddle[] = { { "hips", "" },          { "spine", "hips" }, { "chest", "spine" },
                        { "upper_chest", "chest" }, { "neck", "upper_chest" }, { "head", "neck" },
                        { "jaw", "head" } };

/* One side; "_l" and "_r" are appended. A parent without suffix is in the middle. */
const Row kSide[] = {
    { "eye", "head" },          { "clavicle", "upper_chest" }, { "shoulder", "clavicle" },
    { "elbow", "shoulder" },    { "wrist", "elbow" },
    { "thumb1", "wrist" },      { "thumb2", "thumb1" },        { "thumb3", "thumb2" },
    { "index1", "wrist" },      { "index2", "index1" },        { "index3", "index2" },
    { "middle1", "wrist" },     { "middle2", "middle1" },      { "middle3", "middle2" },
    { "ring1", "wrist" },       { "ring2", "ring1" },          { "ring3", "ring2" },
    { "little1", "wrist" },     { "little2", "little1" },      { "little3", "little2" },
    { "thigh", "hips" },        { "knee", "thigh" },           { "ankle", "knee" },
    { "toe", "ankle" },
};

int find_in(const std::vector<HouseJoint> &all, const std::string &name) {
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].name == name) return static_cast<int>(i);
    return -1;
}

std::vector<HouseJoint> build() {
    std::vector<HouseJoint> all;
    for (const Row &r : kMiddle) {
        const int self = static_cast<int>(all.size());
        all.push_back({ r.name, find_in(all, r.parent), self });
    }
    const int left = static_cast<int>(all.size()), count = static_cast<int>(sizeof(kSide) / sizeof(kSide[0]));
    for (const char *suffix : { "_l", "_r" })
        for (const Row &r : kSide) {
            const std::string sided = std::string(r.parent) + suffix;
            const int parent = find_in(all, sided) >= 0 ? find_in(all, sided) : find_in(all, r.parent);
            all.push_back({ r.name + std::string(suffix), parent, -1 });
        }
    for (int i = 0; i < count; ++i) {
        all[left + i].mirror = left + count + i;
        all[left + count + i].mirror = left + i;
    }
    return all;
}

} // namespace

const std::vector<HouseJoint> &house_joints() {
    static const std::vector<HouseJoint> all = build();
    return all;
}

int house_index(const std::string &name) { return find_in(house_joints(), name); }

} // namespace daimotion

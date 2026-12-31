#include "skeleton.hpp"

namespace daimodel {

namespace {

const size_t kMaxJoints = 255;   /* dai_vertex stores joint indices in a byte */

bool has_suffix(const std::string &name, const char *suffix) {
    return name.size() > 2 && name.compare(name.size() - 2, 2, suffix) == 0;
}

bool read_joint(const Json &j, Skeleton &out, std::string *err) {
    Joint joint;
    joint.name = text(j, "name");
    if (joint.name.empty()) return fail(err, "skeleton: a joint has no name");
    if (out.find(joint.name) >= 0) return fail(err, "skeleton: duplicate joint " + joint.name);
    const std::string parent = text(j, "parent");
    if (!parent.empty()) {
        joint.parent = out.find(parent);
        if (joint.parent < 0) return fail(err, "skeleton: parent " + parent + " must come before " + joint.name);
    }
    joint.pos = vector3(j, "pos", v3(0, 0, 0));
    joint.radius = number(j, "radius", 0.1);
    out.joints.push_back(joint);
    return true;
}

/* { "chain": "arm", "parent", "pos", "to", "joints", "radius": [root, tip] }: joints
 * arm0, arm1, ... evenly from `pos` to `to`, each the child of the one before. */
bool read_chain(const Json &j, Skeleton &out, std::string *err) {
    const std::string prefix = text(j, "chain");
    const int count = integer(j, "joints", 0);
    if (count < 2 || count > static_cast<int>(kMaxJoints))
        return fail(err, "skeleton: chain " + prefix + " needs 2 to 255 \"joints\"");
    const V3 from = vector3(j, "pos", v3(0, 0, 0)), to = vector3(j, "to", v3(0, 1, 0));
    const Json *radius = j.get("radius");
    const bool tapered = radius && radius->type == Json::ARRAY && radius->size() == 2;
    const double root = tapered ? radius->at(0)->num() : number(j, "radius", 0.1);
    const double tip = tapered ? radius->at(1)->num() : root;
    for (int i = 0; i < count; ++i) {
        const double u = static_cast<double>(i) / (count - 1);
        Joint joint;
        joint.name = prefix + std::to_string(i);
        if (out.find(joint.name) >= 0) return fail(err, "skeleton: duplicate joint " + joint.name);
        const std::string parent = i ? prefix + std::to_string(i - 1) : text(j, "parent");
        joint.parent = parent.empty() ? -1 : out.find(parent);
        if (!parent.empty() && joint.parent < 0)
            return fail(err, "skeleton: parent " + parent + " must come before " + joint.name);
        joint.pos = daiblock::add(from, daiblock::mul(daiblock::sub(to, from), u));
        joint.radius = root + (tip - root) * u;
        out.joints.push_back(joint);
    }
    return true;
}

void add_mirrored(Skeleton &out) {
    const size_t count = out.joints.size();
    for (size_t i = 0; i < count; ++i) {
        const Joint left = out.joints[i];
        if (!is_left(left.name) || out.find(mirrored_name(left.name)) >= 0) continue;
        Joint right = left;
        right.name = mirrored_name(left.name);
        right.pos.x = -left.pos.x;
        if (left.parent >= 0) {
            const int twin = out.find(mirrored_name(out.joints[left.parent].name));
            right.parent = twin >= 0 ? twin : left.parent;
        }
        out.joints.push_back(right);
    }
}

} // namespace

int Skeleton::find(const std::string &name) const {
    for (size_t i = 0; i < joints.size(); ++i)
        if (joints[i].name == name) return static_cast<int>(i);
    return -1;
}

bool is_left(const std::string &name) { return has_suffix(name, "_l"); }

std::string mirrored_name(const std::string &name) {
    if (is_left(name)) return name.substr(0, name.size() - 1) + "r";
    if (has_suffix(name, "_r")) return name.substr(0, name.size() - 1) + "l";
    return name;
}

bool read_skeleton(const Json &list, Skeleton &out, std::string *err) {
    if (list.type != Json::ARRAY) return fail(err, "skeleton must be an array of joints");
    for (size_t i = 0; i < list.size(); ++i)
        if (!(list.at(i)->get("chain") ? read_chain : read_joint)(*list.at(i), out, err)) return false;
    add_mirrored(out);
    if (out.joints.size() > kMaxJoints) return fail(err, "skeleton: more than 255 joints");
    return true;
}

} // namespace daimodel

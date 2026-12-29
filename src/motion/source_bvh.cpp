// Biovision hierarchy files.
#include "source.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace daimotion {

namespace {

const size_t kMaxJoints = 512, kMaxFrames = 36000;   /* twenty minutes; a file may claim anything */

struct Joint { std::vector<std::string> channels; V3 offset; };

struct Bvh {
    std::vector<Joint> joints;
    std::vector<double> values;   /* all frames, in channel order */
    size_t per_frame = 0, frames = 0;
    double frame_time = 1.0 / 30;
};

double next_number(std::ifstream &in) {
    std::string word;
    in >> word;
    return std::strtod(word.c_str(), nullptr);
}

bool read_hierarchy(std::ifstream &in, Bvh &bvh, Rig &rig) {
    std::string word;
    std::vector<int> open;
    int current = -1;
    bool end_site = false;
    while (in >> word && word != "MOTION") {
        if (word == "ROOT" || word == "JOINT") {
            std::string name;
            in >> name;
            current = static_cast<int>(rig.nodes.size());
            if (rig.nodes.size() >= kMaxJoints) return false;
            rig.nodes.push_back({ name, open.empty() ? -1 : open.back(), v3(0, 0, 0), Quat{}, 0 });
            bvh.joints.push_back({});
        } else if (word == "End") {
            in >> word;
            end_site = true;
        } else if (word == "{") {
            open.push_back(end_site ? -2 : current);
        } else if (word == "}") {
            if (open.empty()) return false;
            open.pop_back();
            end_site = false;
        } else if (word == "OFFSET") {
            const double x = next_number(in), y = next_number(in), z = next_number(in);
            if (!end_site && current >= 0) bvh.joints[current].offset = v3(x, y, z);
        } else if (word == "CHANNELS" && current >= 0) {
            const int n = static_cast<int>(next_number(in));
            for (int i = 0; i < n && i < 6 && in >> word; ++i) bvh.joints[current].channels.push_back(word);
            bvh.per_frame += bvh.joints[current].channels.size();
        }
    }
    return word == "MOTION" && !rig.nodes.empty() && bvh.per_frame > 0;
}

bool read_motion(std::ifstream &in, Bvh &bvh) {
    std::string word;
    in >> word;   /* Frames: */
    const double frames = next_number(in);
    in >> word >> word;   /* Frame Time: */
    bvh.frame_time = next_number(in);
    if (frames < 1 || frames > kMaxFrames || bvh.frame_time <= 0) return false;
    bvh.frames = static_cast<size_t>(frames);
    bvh.values.reserve(bvh.frames * bvh.per_frame);
    for (size_t i = 0; i < bvh.frames * bvh.per_frame && in >> word; ++i)
        bvh.values.push_back(std::strtod(word.c_str(), nullptr));
    return bvh.values.size() == bvh.frames * bvh.per_frame;
}

Pose pose_of(const Bvh &bvh, const Rig &rig, size_t frame) {
    std::vector<V3> pos;
    std::vector<Quat> rot;
    size_t at = frame * bvh.per_frame;
    for (const Joint &j : bvh.joints) {
        V3 p = j.offset;
        Quat q;
        for (const std::string &channel : j.channels) {
            const double v = bvh.values[at++];
            const char axis = channel.empty() ? 'X' : channel[0];
            if (channel.find("position") != std::string::npos) {
                (axis == 'X' ? p.x : axis == 'Y' ? p.y : p.z) = v;
                continue;
            }
            const V3 about = v3(axis == 'X', axis == 'Y', axis == 'Z');
            q = q * axis_angle(about, v * kPi / 180);
        }
        pos.push_back(p);
        rot.push_back(q);
    }
    return world_pose(rig, pos, rot);
}

} // namespace

bool read_bvh(const std::string &path, Source &out, std::string *err) {
    std::ifstream in(path.c_str());
    if (!in) { *err = "cannot read " + path; return false; }
    Bvh bvh;
    if (!read_hierarchy(in, bvh, out.rig) || !read_motion(in, bvh)) {
        *err = path + " is not a complete BVH file";
        return false;
    }
    for (size_t i = 0; i < out.rig.nodes.size(); ++i) {
        const int p = out.rig.nodes[i].parent;
        out.rig.nodes[i].pos = add(p >= 0 ? out.rig.nodes[p].pos : v3(0, 0, 0), bvh.joints[i].offset);
    }
    if (!finish_rig(out.rig, err)) return false;
    const double length = bvh.frame_time * static_cast<double>(bvh.frames - 1);
    const size_t count = static_cast<size_t>(std::floor(length * kFps + 0.5)) + 1;
    for (size_t i = 0; i < count; ++i) {
        const size_t nearest = static_cast<size_t>(std::floor(i / kFps / bvh.frame_time + 0.5));
        out.frames.push_back(pose_of(bvh, out.rig, std::min(nearest, bvh.frames - 1)));
    }
    const size_t slash = path.find_last_of("/\\");
    out.name = path.substr(slash + 1, path.rfind('.') - slash - 1);
    return true;
}

} // namespace daimotion

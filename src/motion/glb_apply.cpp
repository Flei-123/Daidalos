// Adds animations to an existing .glb and leaves everything else as it was.
#include "glb_apply.hpp"

#include "glb_file.hpp"

#include "../dai_json.hpp"
#include "../dai_json_write.hpp"

#include <algorithm>

namespace daimotion {

namespace {

using daijson::Json;
using daijson::Value;
using glbfile::File;
using glbfile::Growing;

Json animation_json(const daigltf::Animation &a, Growing &g) {
    Json samplers = Json::array(), channels = Json::array();
    for (size_t i = 0; i < a.channels.size(); ++i) {
        const daigltf::Channel &c = a.channels[i];
        Json sampler = Json::object(), channel = Json::object(), target = Json::object();
        const int input = g.add(c.times, 1);
        sampler.set("input", input).set("output", g.add(c.values, c.path == 1 ? 4 : 3));
        target.set("node", c.node).set("path", c.path == 1 ? "rotation" : "translation");
        channel.set("sampler", static_cast<int>(i)).set("target", target);
        samplers.push(sampler);
        channels.push(channel);
    }
    Json out = Json::object();
    out.set("name", a.name).set("samplers", samplers).set("channels", channels);
    if (!a.extras.empty()) out.set("extras", Json::raw(a.extras));
    return out;
}

} // namespace

bool add_animations(const std::string &in, const std::string &out, const std::vector<daigltf::Animation> &animations,
                    std::string *err) {
    File f;
    if (!glbfile::open(in, f)) { *err = in + " is not a readable .glb"; return false; }
    const Value &root = *f.doc.root();
    Growing g(f.bin);
    g.keep(root);
    Json list = Json::array();
    const Value *old = root.get("animations");
    for (size_t i = 0; old && i < old->size(); ++i) {
        const std::string name = old->at(i)->str_at("name", "");
        if (std::none_of(animations.begin(), animations.end(), [&](const daigltf::Animation &a) { return a.name == name; }))
            list.push(Json::from(old->at(i)));
    }
    for (const daigltf::Animation &a : animations) list.push(animation_json(a, g));
    Json document = Json::object(), buffer = Json::object(), buffers = Json::array();
    buffer.set("byteLength", static_cast<unsigned long long>(f.bin.size()));
    buffers.push(buffer);
    for (const daijson::Member &m : root.members)
        if (m.key != "animations" && m.key != "bufferViews" && m.key != "accessors" && m.key != "buffers")
            document.set(m.key, Json::from(m.value));
    document.set("buffers", buffers).set("bufferViews", g.views).set("accessors", g.accessors).set("animations", list);
    if (!glbfile::write(out, document.dump(), f.bin)) { *err = "cannot write " + out; return false; }
    return true;
}

} // namespace daimotion

// Adds animations to an existing .glb and leaves everything else as it was.
#include "glb_apply.hpp"

#include "../dai_json.hpp"
#include "../dai_json_write.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daimotion {

namespace {

using daijson::Json;
using daijson::Value;

const uint32_t kMagic = 0x46546C67, kJsonChunk = 0x4E4F534A, kBinChunk = 0x004E4942;

struct File {
    std::vector<uint8_t> bytes, bin;
    daijson::Document    doc;
};

uint32_t u32(const std::vector<uint8_t> &b, size_t at) {
    uint32_t v = 0;
    std::memcpy(&v, &b[at], 4);
    return v;
}

bool open(const std::string &path, File &f) {
    FILE *in = std::fopen(path.c_str(), "rb");
    if (!in) return false;
    uint8_t chunk[1 << 14];
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), in)) > 0;) f.bytes.insert(f.bytes.end(), chunk, chunk + n);
    std::fclose(in);
    if (f.bytes.size() < 20 || u32(f.bytes, 0) != kMagic) return false;
    bool json = false;
    std::string error;
    for (size_t at = 12; at + 8 <= f.bytes.size();) {
        const size_t size = u32(f.bytes, at);
        if (size > f.bytes.size() - at - 8) return false;
        const char *payload = reinterpret_cast<const char *>(f.bytes.data()) + at + 8;
        if (u32(f.bytes, at + 4) == kJsonChunk) json = f.doc.parse(payload, size, &error);
        if (u32(f.bytes, at + 4) == kBinChunk) f.bin.assign(payload, payload + size);
        at += 8 + size;
    }
    return json;
}

/* The accessors and views of the file, growing by the new ones. */
struct Growing {
    std::vector<uint8_t> &bin;
    Json accessors = Json::array(), views = Json::array();
    int accessor_count = 0, view_count = 0;

    explicit Growing(std::vector<uint8_t> &b) : bin(b) {}

    int add(const std::vector<float> &values, int width) {
        while (bin.size() % 4) bin.push_back(0);
        const size_t at = bin.size(), size = values.size() * sizeof(float);
        bin.resize(at + size);
        std::memcpy(bin.data() + at, values.data(), size);
        Json view = Json::object(), accessor = Json::object();
        view.set("buffer", 0).set("byteOffset", static_cast<unsigned long long>(at))
            .set("byteLength", static_cast<unsigned long long>(size));
        views.push(view);
        accessor.set("bufferView", view_count++).set("componentType", 5126)
            .set("count", static_cast<unsigned long long>(values.size() / width))
            .set("type", width == 1 ? "SCALAR" : width == 3 ? "VEC3" : "VEC4");
        if (width == 1 && !values.empty()) {
            /* glTF demands the bounds of animation input times. */
            Json low = Json::array(), high = Json::array();
            low.push(values.front());
            high.push(values.back());
            accessor.set("min", low).set("max", high);
        }
        accessors.push(accessor);
        return accessor_count++;
    }
};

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

bool write(const std::string &path, const std::string &json, const std::vector<uint8_t> &bin) {
    std::string text = json;
    while (text.size() % 4) text += ' ';
    std::vector<uint8_t> out;
    const auto put = [&](uint32_t v) {
        const uint8_t *p = reinterpret_cast<const uint8_t *>(&v);
        out.insert(out.end(), p, p + 4);
    };
    const size_t padded = (bin.size() + 3) & ~size_t(3);
    put(kMagic);
    put(2);
    put(static_cast<uint32_t>(12 + 8 + text.size() + 8 + padded));
    put(static_cast<uint32_t>(text.size()));
    put(kJsonChunk);
    out.insert(out.end(), text.begin(), text.end());
    put(static_cast<uint32_t>(padded));
    put(kBinChunk);
    out.insert(out.end(), bin.begin(), bin.end());
    out.resize(out.size() + padded - bin.size(), 0);
    const std::string temp = path + ".tmp";
    FILE *f = std::fopen(temp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    if (std::fclose(f) != 0 || !ok) return false;
    std::remove(path.c_str());
    return std::rename(temp.c_str(), path.c_str()) == 0;
}

} // namespace

bool add_animations(const std::string &in, const std::string &out, const std::vector<daigltf::Animation> &animations,
                    std::string *err) {
    File f;
    if (!open(in, f)) { *err = in + " is not a readable .glb"; return false; }
    const Value &root = *f.doc.root();
    const Value *old_views = root.get("bufferViews"), *old_accessors = root.get("accessors");
    Growing g(f.bin);
    for (size_t i = 0; old_views && i < old_views->size(); ++i) g.views.push(Json::from(old_views->at(i)));
    for (size_t i = 0; old_accessors && i < old_accessors->size(); ++i)
        g.accessors.push(Json::from(old_accessors->at(i)));
    g.view_count = old_views ? static_cast<int>(old_views->size()) : 0;
    g.accessor_count = old_accessors ? static_cast<int>(old_accessors->size()) : 0;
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
    if (!write(out, document.dump(), f.bin)) { *err = "cannot write " + out; return false; }
    return true;
}

} // namespace daimotion

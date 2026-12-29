#include "glb_file.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daimotion {
namespace glbfile {

using daijson::Json;
using daijson::Value;

namespace {

const uint32_t kMagic = 0x46546C67, kJsonChunk = 0x4E4F534A, kBinChunk = 0x004E4942;

uint32_t u32(const std::vector<uint8_t> &b, size_t at) {
    uint32_t v = 0;
    std::memcpy(&v, &b[at], 4);
    return v;
}

} // namespace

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

void Growing::keep(const Value &root) {
    const Value *old_views = root.get("bufferViews"), *old_accessors = root.get("accessors");
    for (size_t i = 0; old_views && i < old_views->size(); ++i) views.push(Json::from(old_views->at(i)));
    for (size_t i = 0; old_accessors && i < old_accessors->size(); ++i)
        accessors.push(Json::from(old_accessors->at(i)));
    view_count = old_views ? static_cast<int>(old_views->size()) : 0;
    accessor_count = old_accessors ? static_cast<int>(old_accessors->size()) : 0;
}

int Growing::add_raw(const void *data, size_t size, size_t count, int component_type, const char *type, Json extra) {
    while (bin.size() % 4) bin.push_back(0);
    const size_t at = bin.size();
    bin.resize(at + size);
    std::memcpy(bin.data() + at, data, size);
    Json view = Json::object();
    view.set("buffer", 0).set("byteOffset", static_cast<unsigned long long>(at))
        .set("byteLength", static_cast<unsigned long long>(size));
    views.push(view);
    extra.set("bufferView", view_count++).set("componentType", component_type)
         .set("count", static_cast<unsigned long long>(count)).set("type", type);
    accessors.push(extra);
    return accessor_count++;
}

int Growing::add(const std::vector<float> &values, int width) {
    Json bounds = Json::object();
    if (width == 1 && !values.empty()) {
        /* glTF demands the bounds of animation input times. */
        Json low = Json::array(), high = Json::array();
        low.push(values.front());
        high.push(values.back());
        bounds.set("min", low).set("max", high);
    }
    return add_raw(values.data(), values.size() * sizeof(float), values.size() / width, 5126,
                   width == 1 ? "SCALAR" : width == 3 ? "VEC3" : width == 16 ? "MAT4" : "VEC4", bounds);
}

} // namespace glbfile
} // namespace daimotion

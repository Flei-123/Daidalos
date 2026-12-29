// The slow half of loading a part: disk and parsing, away from the game thread.
#include "parts.hpp"
#include "../game_state.hpp"

#include "dai_vfs.h"

namespace daigame {
namespace {

std::unique_ptr<dailight::BakedLight> read_part_light(const std::string &file) {
    const std::string path = dailight::light_path(file);
    if (!dai_vfs_exists(path.c_str())) return nullptr;
    size_t size = 0;
    void *bytes = dai_vfs_read(path.c_str(), &size);
    if (!bytes) return nullptr;
    auto light = std::make_unique<dailight::BakedLight>();
    std::string error;
    const bool ok = dailight::read_light(static_cast<const uint8_t *>(bytes), size, light.get(), &error);
    dai_vfs_free(bytes);
    if (!ok) log("baked light '%s': %s", path.c_str(), error.c_str());
    return ok ? std::move(light) : nullptr;
}

PartSource read_now(const std::string &file) {
    PartSource out;
    out.doc.reset(dai_doc_create());
    if (!load_scene(out.doc.get(), file, &out.error)) out.doc.reset();
    else out.light = read_part_light(file);
    return out;
}

}  // namespace

std::future<PartSource> read_part(const std::string &file) {
#ifdef __EMSCRIPTEN__
    return std::async(std::launch::deferred, read_now, file);   // the web build has no threads
#else
    return std::async(std::launch::async, read_now, file);
#endif
}

}  // namespace daigame

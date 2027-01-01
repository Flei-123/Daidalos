#include "effect_shaders.hpp"

#include "../game_state.hpp"

#include "dai_vfs.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace daigame {
namespace {

std::map<std::string, int> &known() {
    static std::map<std::string, int> blends;
    return blends;
}

bool plain_name(const std::string &name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

int load(const std::string &look) {
    const std::string source = "assets/shaders/" + look + ".glsl", code = "assets/shaders/" + look + ".spv";
    char disk[1024];
    if (effect_compiler_present() && dai_vfs_exists(source.c_str()) && dai_vfs_real_path(source.c_str(), disk, sizeof(disk))) {
        std::string why;
        if (!compile_effect(disk, &why)) log("shader '%s': %s", look.c_str(), why.c_str());
    }
    size_t bytes = 0;
    void *spirv = dai_vfs_read(code.c_str(), &bytes);
    if (!spirv) return -1;
    const int blend = dai_render_particle_effect(state().renderer, look.c_str(), spirv, bytes);
    dai_vfs_free(spirv);
    if (blend < 0) log("shader '%s': the graphics card refuses %s", look.c_str(), code.c_str());
    return blend;
}

} // namespace

int effect_blend(const std::string &look) {
    if (!plain_name(look)) return -1;
    const auto found = known().find(look);
    if (found != known().end()) return found->second;
    if (!state().renderer) return -1;       // a run without pictures
    const int blend = load(look);
    if (blend < 0) log("emitter.look '%s' is neither built in nor a shader in assets/shaders", look.c_str());
    return known()[look] = blend;
}

void forget_effects() { known().clear(); }

} // namespace daigame

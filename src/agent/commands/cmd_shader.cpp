// shader.build - the particle shaders of a project (docs/EFFECTS.md, "Shaders of your own").
#include "../session.hpp"
#include "../sim_input.hpp"

#include "../../game/effects/effect_shaders.hpp"

#include <algorithm>
#include <filesystem>
#include <vector>

namespace daiagent {
namespace {

namespace fs = std::filesystem;

Result shader_build(const Args &args) {
    SceneRef ref;
    const Result ready = resolve_scene(args, &ref);
    if (!ready.ok) return ready;
    std::vector<fs::path> sources;
    std::error_code none;
    for (const fs::directory_entry &e : fs::directory_iterator(fs::path(ref.project) / "assets" / "shaders", none))
        if (e.path().extension() == ".glsl") sources.push_back(e.path());
    std::sort(sources.begin(), sources.end());
    Json built = Json::array();
    for (const fs::path &source : sources) {
        std::string why;
        if (!daigame::compile_effect(source.string(), &why))
            return Result::fail(code::CHECK_FAILED, source.filename().string() + ": " + why);
        built.push(source.stem().string());
    }
    Json out = Json::object();
    out.set("built", built);
    return Result::success(std::move(out));
}

void register_shader_commands() {
    add_command({ "shader.build",
                  "Compiles assets/shaders/*.glsl (particle shaders, named by emitter.look) and reports errors by line.",
                  session_params(), shader_build });
}

DAI_COMMAND_MODULE(register_shader_commands)

}  // namespace
}  // namespace daiagent

// style.check - does the scene keep to <project>/style.json?
#include "../style_rules.hpp"
#include "../text_file.hpp"

namespace daiagent {
namespace {

Result style_check(const Args &args) {
    SceneFile scene;
    Result result = scene.open(args);
    if (!result.ok) return result;
    std::string text;
    if (!read_text(scene.ref().project + "/style.json", &text))
        return Result::fail(code::NOT_FOUND, "no style.json in the project (docs/GAME_API.md)");
    StyleRules rules;
    result = rules.parse(text);
    if (!result.ok) return result;
    const Json deviations = rules.deviations(scene);
    Json out = Json::object();
    out.set("deviations", deviations).set("count", deviations.size());
    return Result::success(out);
}

void register_style_commands() {
    add_command({ "style.check", "Lists what breaks <project>/style.json: palette, sun, sizes, texel density.",
                  { { "project", STRING, false, "project directory" },
                    { "scene", STRING, false, "scene inside the project" } },
                  style_check });
}

DAI_COMMAND_MODULE(register_style_commands)

}  // namespace
}  // namespace daiagent

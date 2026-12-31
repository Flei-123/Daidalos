// touch.sounds: the recordings behind touches (docs/TOUCH.md) as events of a
// project's sound bank. The table is the choice; the clips are CC0 (FSD50K).
#include "../registry.hpp"
#include "../studio_bridge.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace daiagent {
namespace {

// `start` skips the lead-in of the recording, `length` is what one touch plays.
struct Clip {
    const char *event, *id;
    double start, length;
};

const Clip CLIPS[] = {
    { "touch_metal_hit", "386114", 0.00, 0.60 },  { "touch_metal_slide", "340608", 2.10, 0.45 },
    { "touch_metal_roll", "340510", 0.22, 0.45 }, { "touch_wood_hit", "406273", 0.00, 0.50 },
    { "touch_wood_slide", "221650", 2.90, 0.45 }, { "touch_wood_roll", "103998", 0.08, 0.45 },
    { "touch_stone_hit", "332058", 0.25, 0.50 },  { "touch_stone_slide", "340608", 1.20, 0.45 },
    { "touch_stone_roll", "394856", 11.10, 0.45 }, { "touch_earth_hit", "422751", 0.04, 0.45 },
    { "touch_earth_slide", "394858", 2.90, 0.45 }, { "touch_earth_roll", "394856", 3.00, 0.45 },
    { "touch_snow_hit", "420552", 0.04, 0.45 },   { "touch_snow_slide", "187381", 0.20, 0.45 },
    { "touch_snow_roll", "382275", 6.70, 0.45 },
    // one footfall each, cut right at its onset so that it sounds when the foot lands
    { "touch_metal_step", "421134", 0.045, 0.30 }, { "touch_wood_step", "405112", 0.135, 0.30 },
    { "touch_stone_step", "422756", 0.040, 0.30 }, { "touch_earth_step", "422854", 1.167, 0.30 },
    { "touch_snow_step", "420552", 0.120, 0.35 },
};

Result call(const char *command, const Json &args) {
    const std::string text = args.dump();
    daijson::Document document;
    std::string error;
    if (!document.parse(text.data(), text.size(), &error)) return Result::fail(code::BAD_PARAM, error);
    return dispatch(command, document.root());
}

Result make_event(const Clip &clip, const std::string &project) {
    const std::string wav = project + "/assets/library/fsd50k/" + clip.id + "/" + clip.id + ".wav";
    if (!std::ifstream(wav).good()) {
        Json wanted = Json::object();
        wanted.set("source", "fsd50k").set("id", clip.id).set("project", project);
        const Result imported = call("asset.import", wanted);
        if (!imported.ok) return imported;
    }
    Json layer = Json::object();
    layer.set("source", "sample").set("file", wav).set("start", clip.start).set("length", clip.length);
    Json layers = Json::array();
    layers.push(layer);
    Json recipe = Json::object();
    recipe.set("duration", clip.length).set("peak", -4).set("layers", layers);
    Json build = Json::object();
    build.set("project", project).set("name", clip.event).set("recipe", recipe);
    return call("sound.build", build);
}

Result touch_sounds(const Args &args) {
    const std::string project = audio_project(args);
    if (project.empty()) return Result::fail(code::USAGE, "pass project=");
    Json made = Json::array();
    for (const Clip &clip : CLIPS) {
        const Result result = make_event(clip, project);
        if (!result.ok) return result;
        made.push(clip.event);
    }
    Json out = Json::object();
    out.set("events", made);
    return Result::success(out);
}

void register_touch_commands() {
    add_command({ "touch.sounds",
                  "Puts the sounds of touches into the project's bank: CC0 recordings for hit, slide, roll and footfall of "
                  "metal, wood, stone, earth and snow (docs/TOUCH.md). Without them touches are silent.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" } },
                  touch_sounds, true });
}

DAI_COMMAND_MODULE(register_touch_commands)

}  // namespace
}  // namespace daiagent

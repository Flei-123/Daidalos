// music.* - pieces written as a short score text, played by recorded and synth
// instruments. See docs/SOUND.md.
#include "../studio_bridge.hpp"

namespace daiagent {
namespace {

const Param PROJECT = { "project", STRING, false, "project directory (default: DAI_PROJECT)" };
const Param LIBRARY = { "library", STRING, false, "recorded instruments (default: AULOS_LIBRARY or ~/.cache/aulos/vsco2)" };

// With `layers` the piece also becomes adaptive game music in the project bank.
Result add_game_set(const Args &args, Json *params) {
    if (!args.has("layers")) return Result();
    if (!args.has("name")) return Result::fail(code::USAGE, "layers need a name for the music set");
    Json set = Json::object();
    set.set("name", args.str("name")).set("layers", Json::from(args.raw("layers")));
    if (args.has("stingers")) set.set("stingers", Json::from(args.raw("stingers")));
    if (args.has("fade_beats")) set.set("fade_beats", args.num("fade_beats", 1));
    const std::string bank = audio_path(args, args.str("bank", PROJECT_BANK));
    params->set("bank", bank).set("set", set);
    return Result();
}

Result music_build(const Args &args) {
    Json params = studio_params(args, { "score", "out", "stems" });
    if (!args.has("out")) {
        if (audio_project(args).empty() || !args.has("name"))
            return Result::fail(code::USAGE, "pass out=<file.wav>, or project= with name=");
        params.set("out", audio_path(args, "assets/audio/music/" + args.str("name") + ".wav"));
    }
    const Result set = add_game_set(args, &params);
    if (!set.ok) return set;
    return run_studio("music.build", params);
}

Result music_instruments(const Args &args) { return run_studio("music.instruments", studio_params(args, {})); }

Result music_library(const Args &args) { return run_studio("music.library", studio_params(args, {})); }

void register_music_commands() {
    add_command({ "music.build",
                  "Score text -> finished mix (and stems); with layers also adaptive game music. Format: docs/SOUND.md.",
                  { PROJECT, LIBRARY,
                    { "score", STRING, false, "score file" },
                    { "text", STRING, false, "the score itself, instead of score" },
                    { "out", STRING, false, "wav to write (default assets/audio/music/<name>.wav)" },
                    { "stems", STRING, false, "folder for one wav per track" },
                    { "name", STRING, false, "name of the music set" },
                    { "layers", ARRAY, false, "[{\"tracks\":[..],\"from\":0..1,\"to\":1}] for a looped score" },
                    { "stingers", ARRAY, false, "[{\"name\",\"file\",\"quantize\":\"now|beat|bar\"}], files relative to the bank" },
                    { "fade_beats", NUMBER, false, "length of a layer fade (default 1)" },
                    { "bank", STRING, false, "bank to update (default assets/audio/bank.json)" } },
                  music_build, true });
    add_command({ "music.instruments", "What can play: instruments, articulations, drums, synth presets.",
                  { LIBRARY }, music_instruments });
    add_command({ "music.library", "Measures the downloaded recordings once and writes the instruments.",
                  { LIBRARY }, music_library, true });
}

DAI_COMMAND_MODULE(register_music_commands)

}  // namespace
}  // namespace daiagent

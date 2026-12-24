// sound.* - effects from recipes, the measurements that replace ears, and the
// sound of a running game. See docs/SOUND.md.
#include "../session.hpp"
#include "../sim_input.hpp"
#include "../studio_bridge.hpp"

namespace daiagent {
namespace {

const Param PROJECT = { "project", STRING, false, "project directory (default: DAI_PROJECT)" };

Result sound_build(const Args &args) {
    Json params = studio_params(args, { "recipe_file", "bank", "dir" });
    if (!args.has("bank") && !args.has("dir")) {
        if (audio_project(args).empty())
            return Result::fail(code::USAGE, "pass project= (updates its bank), bank= or dir=");
        params.set("bank", audio_path(args, PROJECT_BANK));
    }
    return run_studio("sound.build", params);
}

Result sound_templates(const Args &args) { return run_studio("sound.templates", studio_params(args, {})); }

Result sound_check(const Args &args) {
    return run_studio("sound.check", studio_params(args, { "file", "score", "stems", "picture" }));
}

// Without out: starts recording what the run mixes. With out: writes and stops.
Result sound_record(const Args &args) {
    const Result ready = ensure_session(args);
    if (!ready.ok) return ready;
    const std::string out = args.has("out") ? audio_path(args, args.str("out")) : std::string();
    if (!daigame::capture_audio(out))
        return Result::fail(code::IO, out.empty() ? "the game has no sound bank"
                                                  : "nothing recorded, or cannot write " + out);
    Json reply = Json::object();
    if (out.empty()) reply.set("recording", true);
    else reply.set("file", out);
    return Result::success(reply);
}

void register_sound_commands() {
    add_command({ "sound.build",
                  "Effect from a template or recipe -> wav (and an event in the project bank).",
                  { PROJECT,
                    { "name", STRING, true, "event and file name" },
                    { "template", STRING, false, "impact whoosh riser engine laser door thunder footstep" },
                    { "recipe", OBJECT, false, "own recipe (docs/SOUND.md)" },
                    { "recipe_file", STRING, false, "recipe as a file" },
                    { "bank", STRING, false, "bank to update (default assets/audio/bank.json)" },
                    { "dir", STRING, false, "only write the files into this folder" },
                    { "seed", INTEGER, false, "same seed, same sound (default 1)" },
                    { "variations", INTEGER, false, "takes the bank picks from (1..16)" },
                    { "size", NUMBER, false, "0.3 small .. 3 huge" },
                    { "tone", NUMBER, false, "0 dark .. 1 bright" },
                    { "length", NUMBER, false, "seconds" },
                    { "rpm", NUMBER, false, "engine" },
                    { "surface", STRING, false, "footstep: stone wood gravel grass metal" } },
                  sound_build, true });
    add_command({ "sound.templates", "The effect templates; with template= its recipe, ready to edit.",
                  { { "template", STRING, false, "template name" }, { "size", NUMBER, false, "see sound.build" },
                    { "tone", NUMBER, false, "see sound.build" }, { "length", NUMBER, false, "see sound.build" },
                    { "rpm", NUMBER, false, "see sound.build" }, { "surface", STRING, false, "see sound.build" } },
                  sound_templates });
    add_command({ "sound.check",
                  "Measures a sound file: loudness, bands, stereo, clicks, gaps, wrong notes, spectrogram.",
                  { PROJECT,
                    { "file", STRING, true, "wav, flac or mp3" },
                    { "score", STRING, false, "score it was built from: tempo and wrong notes" },
                    { "stems", STRING, false, "stems of music.build: checks each instrument" },
                    { "picture", STRING, false, "png to write" },
                    { "profile", STRING, false, "orchestral (default) or none" } },
                  sound_check });
    add_command({ "sound.record",
                  "Records what the running game mixes: call without out to start, with out=file.wav to save.",
                  join_params(session_params(), { { "out", STRING, false, "wav to write" } }),
                  sound_record, true });
}

DAI_COMMAND_MODULE(register_sound_commands)

}  // namespace
}  // namespace daiagent

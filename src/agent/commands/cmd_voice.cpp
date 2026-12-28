// voice.speak / voice.sing - Aulos' synthesizer (aulos_voice.h) to a wav file,
// with the word times and, on request, the sounds and the mouth curve.
#include "../session.hpp"
#include "../sim_input.hpp"
#include "../studio_bridge.hpp"

#include "dai_audio_voice.h"

#include <filesystem>
#include <memory>

namespace daiagent {
namespace {

struct SpeechFree {
    void operator()(dai_speech *speech) const { dai_speech_free(speech); }
};

typedef dai_speech_word (*MarkAt)(const dai_speech *, uint32_t);

Json marks(const dai_speech *speech, uint32_t count, MarkAt at) {
    Json list = Json::array();
    for (uint32_t i = 0; i < count; ++i) {
        const dai_speech_word m = at(speech, i);
        Json o = Json::object();
        o.set("text", m.text).set("start", m.start).set("end", m.end);
        list.push(o);
    }
    return list;
}

Json mouth_curve(const dai_speech *speech) {
    const float *values = nullptr;
    uint32_t rate = 0;
    const uint32_t count = dai_speech_mouth(speech, &values, &rate);
    Json list = Json::array();
    for (uint32_t i = 0; i < count; ++i) list.push(values[i]);
    Json o = Json::object();
    o.set("rate", rate).set("values", list);
    return o;
}

// Passes voice and lang through; the synthesizer checks them.
void copy_voice(const Args &args, Json &request) {
    for (const char *key : { "voice", "lang" })
        if (args.has(key)) request.set(key, Json::from(args.raw(key)));
}

Result render(const Args &args, const Json &request) {
    char why[256] = { 0 };
    const std::unique_ptr<dai_speech, SpeechFree> speech(
        dai_speech_render(request.dump().c_str(), why, sizeof(why)));
    if (!speech) return Result::fail(code::USAGE, why);
    const std::string out = audio_path(args, args.str("out"));
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(out).parent_path(), ignored);
    if (!dai_speech_save(speech.get(), out.c_str())) return Result::fail(code::IO, "cannot write " + out);
    Json reply = Json::object();
    reply.set("file", out).set("seconds", dai_speech_seconds(speech.get()))
         .set("words", marks(speech.get(), dai_speech_word_count(speech.get()), dai_speech_word_at));
    if (args.flag("lips", false))
        reply.set("sounds", marks(speech.get(), dai_speech_phone_count(speech.get()), dai_speech_phone_at))
             .set("mouth", mouth_curve(speech.get()));
    return Result::success(reply);
}

Result voice_speak(const Args &args) {
    Json request = Json::object();
    request.set("text", args.str("text"));
    copy_voice(args, request);
    return render(args, request);
}

Result voice_sing(const Args &args) {
    Json sing = Json::object(), request = Json::object();
    sing.set("notes", Json::from(args.raw("notes")));
    if (args.has("tempo")) sing.set("tempo", Json::from(args.raw("tempo")));
    request.set("sing", sing);
    copy_voice(args, request);
    return render(args, request);
}

void register_voice_commands() {
    const std::vector<Param> common = {
        { "out", STRING, true, "wav to write" },
        { "voice", ANY, false, "default 1961 robot speaker gibber, or an object like aulos/voices/*.json" },
        { "lang", STRING, false, "de or en (default en)" },
        { "lips", BOOLEAN, false, "also the sounds with their times and the mouth curve" },
        { "project", STRING, false, "out is relative to it" },
    };
    add_command({ "voice.speak", "Speaks a text with the built in synthesizer -> wav and word times.",
                  join_params({ { "text", STRING, true, "what to say" } }, common), voice_speak });
    add_command({ "voice.sing", "Sings notes with syllables -> wav and word times.",
                  join_params({ { "notes", ARRAY, true,
                                  "[[pitch, beats, syllable], ...]; \"r\" rests, \"/...\" gives SAMPA sounds" },
                                { "tempo", NUMBER, false, "beats per minute" } }, common),
                  voice_sing });
}

DAI_COMMAND_MODULE(register_voice_commands)

}  // namespace
}  // namespace daiagent

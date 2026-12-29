// motion.lips - mouth shapes for a recording, and on a figure's jaw.
#include "../registry.hpp"
#include "../text_file.hpp"

#include "dai_audio_voice.h"
#include "../../motion/clip_extras.hpp"
#include "../../motion/glb.hpp"
#include "../../motion/glb_apply.hpp"
#include "../../motion/lips/lips.hpp"

#include <filesystem>

namespace daiagent {
namespace {

using daimotion::lips::kLipFps;
using daimotion::lips::kShapeNames;
using daimotion::lips::kShapes;

const double kJawDegrees = 18;   /* jawOpen 1 on a figure without morph targets */

/* Aulos reads the text so the sounds and their order are known. */
bool reference_of(const std::string &text, const std::string &lang, daimotion::lips::Sound &sound,
                  std::vector<daimotion::lips::Phone> &phones, std::string *error) {
    Json request = Json::object();
    request.set("text", text).set("lang", lang);
    const std::string json = request.dump();
    char why[256] = { 0 };
    dai_speech *speech = dai_speech_render(json.c_str(), why, sizeof(why));
    if (!speech) { *error = why; return false; }
    for (uint32_t i = 0; i < dai_speech_phone_count(speech); ++i) {
        const dai_speech_word p = dai_speech_phone_at(speech, i);
        phones.push_back({ p.start, p.end, p.text });
    }
    const std::string wav = (std::filesystem::temp_directory_path() / "dai_lips_reference.wav").string();
    const bool saved = dai_speech_save(speech, wav.c_str()) != 0;
    dai_speech_free(speech);
    const bool ok = saved && daimotion::lips::read_wav(wav, sound, error);
    std::error_code ignored;
    std::filesystem::remove(wav, ignored);
    return ok;
}

Json channels_of(const daimotion::lips::Track &track) {
    Json channels = Json::object(), jaw = Json::array();
    for (int s = 0; s < kShapes; ++s) {
        Json values = Json::array();
        bool used = false;
        for (const auto &frame : track.shapes) {
            values.push(static_cast<int>(frame[s] * 1000 + 0.5f) / 1000.0);
            used = used || frame[s] > 0;
        }
        if (used) channels.set(kShapeNames[s], values);
    }
    for (float v : track.jaw) jaw.push(static_cast<int>(v * 1000 + 0.5f) / 1000.0);
    channels.set("jawOpen", jaw);
    return channels;
}

/* A clip that turns the figure's jaw joint with the words. Only the jaw is
 * needed: a talking head or a half figure has no complete skeleton. */
bool put_on_jaw(const daimotion::lips::Track &track, const std::string &model, const std::string &out,
                const std::string &clip, std::string *error) {
    daimotion::Glb glb;
    daimotion::Rig rig;
    std::vector<int> nodes;
    if (!glb.open(model, error)) return false;
    glb.tree(rig, &nodes);
    int jaw = -1;
    for (size_t i = 0; i < rig.nodes.size(); ++i)
        if (rig.nodes[i].name == "jaw") jaw = static_cast<int>(i);
    if (jaw < 0) { *error = model + " has no jaw joint"; return false; }
    const int parent = rig.nodes[jaw].parent;
    const daimotion::Quat above = parent < 0 ? daimotion::Quat{} : rig.nodes[parent].rot;
    /* A figure's left is +X, turning about it lowers a chin that points to +Z. */
    const daimotion::V3 across = daimotion::v3(1, 0, 0);
    daigltf::Channel channel;
    channel.node = nodes[jaw];
    channel.path = 1;
    for (size_t i = 0; i < track.jaw.size(); ++i) {
        const daimotion::Quat open = daimotion::axis_angle(across, track.jaw[i] * kJawDegrees * daimotion::kPi / 180);
        const daimotion::Quat q = daimotion::normalised(daimotion::conj(above) * open * rig.nodes[jaw].rot);
        channel.times.push_back(static_cast<float>(i / kLipFps));
        for (double v : { q.x, q.y, q.z, q.w }) channel.values.push_back(static_cast<float>(v));
    }
    daigltf::Animation animation;
    animation.name = clip;
    animation.extras = daimotion::clip_extras(false, 0, 0);
    animation.channels.push_back(channel);
    return daimotion::add_animations(model, out, { animation }, error);
}

Result motion_lips(const Args &args) {
    daimotion::lips::Sound recording, reference;
    std::vector<daimotion::lips::Phone> phones;
    std::string error;
    if (!daimotion::lips::read_wav(args.str("wav"), recording, &error)) return Result::fail(code::IO, error);
    const std::string text = args.str("text");
    if (!text.empty()) {
        if (!reference_of(text, args.str("lang", "en"), reference, phones, &error))
            return Result::fail(code::BAD_PARAM, error);
        phones = daimotion::lips::align(reference, recording, phones);
    } else {
        phones = daimotion::lips::guess_phones(recording);
    }
    const daimotion::lips::Track track = daimotion::lips::track_of(recording, phones);
    Json data = Json::object();
    data.set("fps", kLipFps).set("frames", static_cast<int>(track.jaw.size())).set("aligned_to_text", !text.empty());
    Json sounds = Json::array();
    for (const daimotion::lips::Phone &p : phones) {
        Json one = Json::object();
        one.set("text", p.sampa).set("start", p.start).set("end", p.end);
        sounds.push(one);
    }
    if (!text.empty()) data.set("sounds", sounds);
    if (args.has("out")) {
        Json file = Json::object();
        file.set("fps", kLipFps).set("channels", channels_of(track));
        if (!write_text(args.str("out"), file.dump())) return Result::fail(code::IO, "cannot write " + args.str("out"));
        data.set("out", args.str("out"));
    } else {
        data.set("channels", channels_of(track));
    }
    if (args.has("model")) {
        const std::string out = args.str("model_out", args.str("model"));
        if (!put_on_jaw(track, args.str("model"), out, args.str("clip", "talk"), &error))
            return Result::fail(code::BAD_PARAM, error);
        data.set("model", out).set("clip", args.str("clip", "talk"));
    }
    return Result::success(data);
}

void register_motion_lips_commands() {
    add_command({ "motion.lips",
                  "The 15 mouth shapes and jawOpen at 30/s from a recording; with its text the timing is aligned.",
                  { { "wav", STRING, true, "the recording" },
                    { "text", STRING, false, "what is said" },
                    { "lang", STRING, false, "de or en (default en)" },
                    { "out", STRING, false, "JSON file for the track (default: in the answer)" },
                    { "model", STRING, false, ".glb with a jaw joint that gets the words as a clip" },
                    { "model_out", STRING, false, ".glb to write (default: the model)" },
                    { "clip", STRING, false, "name of that clip (default talk)" } },
                  motion_lips, true });
}

DAI_COMMAND_MODULE(register_motion_lips_commands)

}  // namespace
}  // namespace daiagent

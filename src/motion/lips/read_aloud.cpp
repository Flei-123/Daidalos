#include "read_aloud.hpp"

#include "../../dai_json_write.hpp"
#include "dai_audio_voice.h"

#include <chrono>
#include <filesystem>
#include <memory>

namespace daimotion {
namespace lips {

namespace {

struct SpeechFree {
    void operator()(dai_speech *speech) const { dai_speech_free(speech); }
};

/* Aulos hands its samples out as a file only. The clock keeps two readers apart. */
bool samples_of(const dai_speech *speech, Sound *out, std::string *err) {
    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::error_code ignored;
    const std::filesystem::path wav = std::filesystem::temp_directory_path(ignored) / ("dai-read-" + std::to_string(stamp) + ".wav");
    const bool saved = dai_speech_save(speech, wav.string().c_str()) != 0;
    const bool ok = saved && read_wav(wav.string(), *out, err);
    if (!saved) *err = "cannot write " + wav.string();
    std::filesystem::remove(wav, ignored);
    return ok;
}

} // namespace

bool read_aloud(const std::string &text, const std::string &lang, Sound *out, std::vector<Phone> *phones,
                std::string *err) {
    const std::string request = daijson::Json::object().set("text", text).set("lang", lang).dump();
    char why[256] = { 0 };
    const std::unique_ptr<dai_speech, SpeechFree> speech(dai_speech_render(request.c_str(), why, sizeof(why)));
    if (!speech) { *err = why; return false; }
    phones->clear();
    for (uint32_t i = 0; i < dai_speech_phone_count(speech.get()); ++i) {
        const dai_speech_word p = dai_speech_phone_at(speech.get(), i);
        phones->push_back({ p.start, p.end, p.text });
    }
    return samples_of(speech.get(), out, err);
}

bool lips_of(const Sound &recording, const std::string &text, const std::string &lang, std::vector<Phone> *phones,
             Track *out, std::string *err) {
    if (text.empty()) {
        *phones = guess_phones(recording);
    } else {
        Sound reference;
        if (!read_aloud(text, lang, &reference, phones, err)) return false;
        *phones = align(reference, recording, *phones);
    }
    *out = track_of(recording, *phones);
    return true;
}

} // namespace lips
} // namespace daimotion

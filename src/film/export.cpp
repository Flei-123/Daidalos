#include "export.hpp"

#include "audio_mix.hpp"
#include "darkroom.hpp"
#include "encoder.hpp"
#include "game.hpp"
#include "projector.hpp"
#include "temp_file.hpp"
#include "wav_file.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace daifilm {
namespace {

const int PROGRESS_EVERY = 100;     // pictures

double since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// The samples of pictures [first, last) out of the whole film's mix.
std::vector<float> sound_of(const Mix &mix, int fps, int first, int last) {
    const size_t from = (size_t)((uint64_t)first * MIX_RATE / fps) * 2;
    const size_t to = std::min(mix.stereo.size(), (size_t)((uint64_t)last * MIX_RATE / fps) * 2);
    return std::vector<float>(mix.stereo.begin() + std::min(from, to), mix.stereo.begin() + to);
}

// Writes the WAV ffmpeg reads, or the one that stays beside single pictures.
bool write_sound(const Mix &mix, const Film &film, int first, int last, const std::string &path, double *peak,
                 std::string *error) {
    if (mix.silent()) return true;
    *peak = daigame::write_wav(path.c_str(), sound_of(mix, film.fps, first, last), MIX_RATE);
    if (*peak >= 0) return true;
    *error = "cannot write " + path;
    return false;
}

bool draw(const Film &film, Projector &projector, Encoder &encoder, int first, int last, ExportReport *report,
          std::string *error) {
    const auto start = std::chrono::steady_clock::now();
    Darkroom darkroom(film, projector.titles(), encoder);
    const auto deliver = [&](Plate &&plate, std::string *why) {
        if (!plate.beneath && ++report->pictures % PROGRESS_EVERY == 0)
            daigame::log("film: %d of %d pictures, %.0f s", report->pictures, last - first, since(start));
        return darkroom.take(std::move(plate), why);
    };
    if (!projector.draw(first, last, deliver, error) || !darkroom.close(error)) return false;
    report->picture_ms = since(start) * 1000 / std::max(1, report->pictures);
    report->spent = projector.spent();
    report->spent.finish = darkroom.spent().finish;
    report->spent.encode = darkroom.spent().encode;
    return true;
}

}  // namespace

std::string bank_path(const Film &film, const std::string &project) {
    std::string bank = !film.bank.empty() ? film.bank : std::string(daigame::boot().audio_bank);
    if (bank.empty()) bank = daigame::written_bank(project);
    return bank.empty() ? "" : project + "/" + bank;
}

bool export_film(const Film &film, const Export &what, ExportReport *report, std::string *error) {
    const auto start = std::chrono::steady_clock::now();
    *report = ExportReport{};
    const int first = std::max(0, film.picture_at(what.from));
    const int last = what.to < 0 ? film.pictures()
                                 : std::min(film.pictures(), film.picture_at(what.to));
    if (first >= last) {
        *error = "from/to leave no picture of the film";
        return false;
    }
    Stage stage(film);
    const Span span{ first / (double)film.fps, last / (double)film.fps };
    if (!stage.check_names(error, span)) return false;
    Projector projector(film, stage, what.project);
    if (!projector.screens().open_all(error) || !projector.titles().open_all(error)) return false;
    Mix mix;
    Film heard = film;
    const std::string bank = bank_path(film, what.project);
    // A film without any bank has no events to play touches with.
    if (!bank.empty() && !with_touch_sounds(film, stage, span, &heard, error)) return false;
    if (!mix_film(heard, what.project, bank, &mix, error)) return false;
    report->loudness = mix.lufs;
    const bool video = what.out.size() > 4 && what.out.compare(what.out.size() - 4, 4, ".mp4") == 0;
    TempFile scratch("film.wav");
    Encoder encoder;
    const VideoFormat format{ film.width, film.height, film.fps, (last - first) / (double)film.fps };
    // the folder has to exist before the sound can be put into it
    if (!video && !encoder.open(what.out, format, "", error)) return false;
    const std::string wav = video ? scratch.path() : what.out + "/audio.wav";
    if (!write_sound(mix, film, first, last, wav, &report->sound_peak, error)) return false;
    if (video && !encoder.open(what.out, format, mix.silent() ? "" : wav, error)) return false;
    const bool made = draw(film, projector, encoder, first, last, report, error) && encoder.close(error);
    projector.release();
    report->seconds = since(start);
    return made;
}

}  // namespace daifilm

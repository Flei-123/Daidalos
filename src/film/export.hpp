// Renders a span of a film with its sound into a video (or single pictures).
#ifndef DAI_FILM_EXPORT_HPP
#define DAI_FILM_EXPORT_HPP

#include "film.hpp"
#include "spent.hpp"

#include <string>

namespace daifilm {

struct Export {
    std::string project;            // folder the film's files are relative to
    std::string out;                // .mp4 or a folder
    double from = 0, to = -1;       // film seconds, to < 0 = the end
};

struct ExportReport {
    int pictures = 0;
    double seconds = 0;             // wall clock for everything
    double picture_ms = 0;          // mean time of one picture
    double sound_peak = -1;         // -1 = silent film
    double loudness = 0;            // LUFS of the whole film's sound
    Spent spent;                    // on the pictures
};

// The running session must hold the film's size and a renderer.
bool export_film(const Film &film, const Export &what, ExportReport *report, std::string *error);

// The bank the film's sound events come from, as a path on disk ("" = none).
std::string bank_path(const Film &film, const std::string &project);

}  // namespace daifilm

#endif

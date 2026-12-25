// Makes the pictures of a film in the running game's renderer: several moments
// per picture for motion blur and clean edges, footage, dissolves, titles, fades.
#ifndef DAI_FILM_PROJECTOR_HPP
#define DAI_FILM_PROJECTOR_HPP

#include "film.hpp"
#include "footage.hpp"
#include "pixels.hpp"
#include "screens.hpp"
#include "stage.hpp"
#include "title/paint.hpp"

#include <map>
#include <string>

namespace daifilm {

class Projector {
public:
    Projector(const Film &film, Stage &stage, const std::string &project)
        : film_(film), stage_(stage), titles_(film.titles, project), screens_(film, project) {}

    // Picture number `index` as the film shows it.
    bool picture(int index, Picture *out, std::string *error);
    // The moment `time` of one shot without fades or dissolve, with its titles
    // and a label; for contact sheets and checks.
    bool still(const Shot &shot, double time, const std::string &label, Picture *out, std::string *error);

    // Before the renderer goes away.
    void release() {
        screens_.release();
        footage_.release();
    }

    // The film's recordings, to open them early and to ask what they met.
    Screens &screens() { return screens_; }
    // Likewise the fonts of its titles.
    Titles &titles() { return titles_; }

private:
    struct Exposure {
        int samples;
        double shutter;         // seconds
        double low, high;       // of the shot: blur does not reach over a cut
    };
    bool expose(const Shot &shot, double time, const Exposure &exposure, Picture *out, std::string *error);
    bool sources(const Shot &shot, double time, std::string *error);
    bool add_titles(double time, Picture *picture, std::string *error);
    bool take(const Shot &shot, double time, double high, Picture *out, std::string *error);
    bool outgoing(size_t shot, int index, Picture *out, std::string *error);

    const Film &film_;
    Stage &stage_;
    Titles titles_;
    Screens screens_;
    Footage footage_;
    std::map<int, Picture> tail_;      // of the shot that dissolves away
    size_t tail_of_ = (size_t)-1;
};

}  // namespace daifilm

#endif

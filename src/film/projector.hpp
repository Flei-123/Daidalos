// Has the running game's renderer draw the pictures of a film: many moments gathered
// into each, footage, and the shots that dissolve away.
#ifndef DAI_FILM_PROJECTOR_HPP
#define DAI_FILM_PROJECTOR_HPP

#include "film.hpp"
#include "finisher.hpp"
#include "footage.hpp"
#include "screens.hpp"
#include "spent.hpp"
#include "stage.hpp"
#include "title/paint.hpp"

#include <deque>
#include <functional>
#include <string>

namespace daifilm {

struct Exposure {
    int samples;
    double shutter;         // seconds
    double low, high;       // of the shot: blur does not reach over a cut
};

class Projector {
public:
    // Gets every plate, in the order of the pictures. False stops the film.
    typedef std::function<bool(Plate &&, std::string *error)> Deliver;

    Projector(const Film &film, Stage &stage, const std::string &project)
        : film_(film), stage_(stage), titles_(film.titles, project), screens_(film, project) {}

    // Draws what the pictures [first, last) need. The plates of the last ones come only
    // while the next are drawn, or at the end.
    bool draw(int first, int last, const Deliver &deliver, std::string *error);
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
    const Spent &spent() const { return spent_; }

private:
    struct OnTheWay {
        int index;
        bool beneath;
    };
    bool pass_over_last(const Shot &shot, double time, const Exposure &exposure, std::string *error);
    bool expose(const Shot &shot, double time, const Exposure &exposure, std::string *error);
    bool sources(const Shot &shot, double time, std::string *error);
    float smeared(const Shot &shot, double moment, double length);
    bool take(const Shot &shot, double high, OnTheWay what, const Deliver &deliver, std::string *error);
    bool collect(const Deliver &deliver, std::string *error);
    bool dissolving_away(const Shot &before, const Shot &after, int first, int last, const Deliver &deliver,
                         std::string *error);

    const Film &film_;
    Stage &stage_;
    Titles titles_;
    Screens screens_;
    Footage footage_;
    Spent spent_;
    std::deque<OnTheWay> on_the_way_;       // out of the renderer, oldest first
    const Shot *last_shot_ = nullptr;       // of the last frame drawn, and its moment
    double last_moment_ = 0;
};

}  // namespace daifilm

#endif

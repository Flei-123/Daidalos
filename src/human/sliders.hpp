// The sliders of a person: what they are called, what they may be, and which
// shapes they pull at.
#ifndef DAI_HUMAN_SLIDERS_HPP
#define DAI_HUMAN_SLIDERS_HPP

#include "pack.hpp"

#include "../modelling/json_read.hpp"

namespace daihuman {

const double YOUNGEST = 18, OLDEST = 90;

/* The large ones. 0..1 with the average at 0.5, where nothing else is said. */
struct Build {
    double age = 35;               /* years */
    double male = 0.5;             /* 0 woman .. 1 man */
    double height = 0;             /* metres, 0 = as the other sliders make it */
    double muscle = 0.5, weight = 0.5, proportions = 0.5, bust = 0.5;
    double african = 0, asian = 0, european = 1;    /* any amounts, only their ratio counts */
};

/* A fine one: -1..1 around the average, or 0..1 where only one direction makes sense. */
struct Slider {
    const char *name;
    const char *less, *more;       /* shapes; "@" stands for the left and the right one */
    const char *about;
    double low() const { return *less ? -1 : 0; }
};
const std::vector<Slider> &face_sliders();
const std::vector<Slider> &body_sliders();
const std::vector<Slider> &creature_sliders();

struct Pull { const Shape *shape; double amount; };

struct Person {
    Build build;
    std::vector<std::pair<const Slider *, double>> fine;
};

/* An optional 0..1; an error elsewhere. */
bool read_share(const daimodel::Json &human, const char *key, double *out, std::string *err);
/* Reads "age", "gender", "height", ..., "seed", "face", "body" and "creature". */
bool read_person(const daimodel::Json &human, Person *out, std::string *err);

std::vector<Pull> pulls_of(const Pack &pack, const Person &person);
/* The whole way to the tallest or the smallest such person. */
std::vector<Pull> height_pulls(const Pack &pack, const Build &build, bool taller);

} // namespace daihuman

#endif

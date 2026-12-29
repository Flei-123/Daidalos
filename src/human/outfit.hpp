// Which skin, hair and clothes a recipe asks for, in words, and what is taken where
// it says nothing.
#ifndef DAI_HUMAN_OUTFIT_HPP
#define DAI_HUMAN_OUTFIT_HPP

#include "catalogue.hpp"
#include "sliders.hpp"

namespace daihuman {

/* One thing to wear. */
struct Choice {
    const Item *item = nullptr;
    bool        coloured = false;
    V3          colour = daimodel::v3(1, 1, 1);
};

/* Skins are mixed: a face of 50 is part middle aged, part old. */
struct SkinShare { const Item *item; double share; };

struct Tone {                              /* how the photographed skin is changed */
    V3     tint = daimodel::v3(1, 1, 1);
    double contrast = 1, roughness = 0.52;
    double sweat = 0;                      /* 0 dry .. 1 dripping */
};

struct Outfit {
    std::vector<SkinShare> skin;
    Tone                   tone;
    Choice                 eyes, teeth, lashes, brows, hair, beard;    /* no item = none */
    std::vector<Choice>    clothes;
    std::vector<std::string> notes;        /* what was added without being asked for */
};

bool read_outfit(const daimodel::Json &human, const Build &build, Outfit *out, std::string *err);

/* Names a recipe may use for "skin" besides the photographed ones. */
std::vector<std::string> tone_names();

} // namespace daihuman

#endif

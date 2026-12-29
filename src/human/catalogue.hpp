// Everything a person can wear or be made of, by the name a recipe uses.
#ifndef DAI_HUMAN_CATALOGUE_HPP
#define DAI_HUMAN_CATALOGUE_HPP

#include <string>
#include <vector>

namespace daihuman {

enum class Kind { SKIN, EYES, HAIR, BEARD, BROWS, LASHES, TEETH, CLOTHES };

/* What a piece of clothing dresses, one bit each. */
enum Dresses : unsigned { NOTHING = 0, TOP = 1, LEGS = 2, FEET = 4, HEAD = 8, HANDS = 16, WHOLE = TOP | LEGS };

struct Item {
    const char *name;
    Kind        kind;
    const char *archive, *file;      /* file inside the archive; without an archive: a cut of headwear.hpp */
    const char *fits;                /* "male", "female", or "" for both; others still fit, they look odd */
    unsigned    dresses;
    double      roughness;
    const char *about;
    int         depth = 0;           /* overrides the published order of layers, 0 = keeps it */
};

const std::vector<Item> &catalogue();
const char *kind_name(Kind kind);
const Item *find_item(Kind kind, const std::string &name);
std::vector<std::string> item_names(Kind kind);

/* Colours a piece can be asked for by name: "overall_orange". */
struct Colour { const char *name; double r, g, b; };
const std::vector<Colour> &colours();
const Colour *find_colour(const std::string &name);

} // namespace daihuman

#endif

#include "catalogue.hpp"

namespace daihuman {

namespace {

#define SYSTEM "makehuman_system_assets"
#define WORN(folder, id) folder "/" id "/" id ".mhclo"

const Kind CLOTHES = Kind::CLOTHES;
const int OVER_ALL = 90;           /* a depth: hangs over whatever else is worn */

} // namespace

const std::vector<Item> &catalogue() {
    static const std::vector<Item> all = {
#include "catalogue_body.inc"
#include "catalogue_clothes.inc"
    };
    return all;
}

const char *kind_name(Kind kind) {
    static const char *const NAMES[] = { "skin", "eyes", "hair", "beard", "brows", "lashes", "teeth", "clothes" };
    return NAMES[size_t(kind)];
}

const Item *find_item(Kind kind, const std::string &name) {
    for (const Item &i : catalogue()) if (i.kind == kind && name == i.name) return &i;
    return nullptr;
}

std::vector<std::string> item_names(Kind kind) {
    std::vector<std::string> out;
    for (const Item &i : catalogue()) if (i.kind == kind) out.push_back(i.name);
    return out;
}

const std::vector<Colour> &colours() {
    static const std::vector<Colour> all = {
        { "black", 0.09, 0.09, 0.1 },   { "white", 0.88, 0.88, 0.86 },  { "grey", 0.45, 0.45, 0.46 },
        { "red", 0.62, 0.1, 0.09 },     { "orange", 0.86, 0.36, 0.07 }, { "yellow", 0.85, 0.68, 0.14 },
        { "green", 0.16, 0.36, 0.18 },  { "olive", 0.31, 0.32, 0.2 },   { "blue", 0.16, 0.3, 0.58 },
        { "navy", 0.1, 0.13, 0.25 },    { "purple", 0.34, 0.17, 0.42 }, { "pink", 0.82, 0.48, 0.58 },
        { "brown", 0.33, 0.21, 0.13 },  { "beige", 0.72, 0.62, 0.48 },  { "khaki", 0.55, 0.48, 0.33 },
        { "blond", 0.72, 0.56, 0.34 },  { "ginger", 0.55, 0.25, 0.1 },  { "silver", 0.66, 0.66, 0.65 },
    };
    return all;
}

const Colour *find_colour(const std::string &name) {
    for (const Colour &c : colours()) if (name == c.name) return &c;
    return nullptr;
}

} // namespace daihuman

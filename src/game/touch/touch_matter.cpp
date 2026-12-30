#include "touch.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace daigame {
namespace {

const char *const NAMES[] = { "metal", "wood", "stone", "earth", "snow", "rubber" };
const char *const KINDS[] = { "hit", "slide", "roll", "step" };

// First match wins, so the more telling words come first.
const struct { const char *word; Matter matter; } WORDS[] = {
    { "snow", Matter::SNOW },      { "rail", Matter::METAL },   { "iron", Matter::METAL },
    { "steel", Matter::METAL },    { "metal", Matter::METAL },  { "chrome", Matter::METAL },
    { "paint", Matter::METAL },    { "timber", Matter::WOOD },  { "wood", Matter::WOOD },
    { "plank", Matter::WOOD },     { "board", Matter::WOOD },   { "trestle", Matter::WOOD },
    { "crate", Matter::WOOD },     { "barrel", Matter::WOOD },  { "concrete", Matter::STONE },
    { "stone", Matter::STONE },    { "rock", Matter::STONE },   { "road", Matter::STONE },
    { "paving", Matter::STONE },   { "brick", Matter::STONE },  { "asphalt", Matter::STONE },
    { "gravel", Matter::EARTH },   { "tyre", Matter::RUBBER },  { "rubber", Matter::RUBBER },
    { "earth", Matter::EARTH },    { "dirt", Matter::EARTH },   { "mud", Matter::EARTH },
    { "soil", Matter::EARTH },     { "grass", Matter::EARTH },  { "sand", Matter::EARTH },
};

std::string lowered(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return text;
}

bool find_word(const std::string &text, Matter *out) {
    for (const auto &entry : WORDS)
        if (text.find(entry.word) != std::string::npos) {
            *out = entry.matter;
            return true;
        }
    return false;
}

}  // namespace

const char *matter_name(Matter matter) { return NAMES[(int)matter]; }
const char *touch_kind_name(TouchKind kind) { return KINDS[(int)kind]; }

Matter matter_of(const char *explicit_name, const std::string &material, const std::string &name, Matter otherwise) {
    for (int i = 0; i < (int)Matter::COUNT; ++i)
        if (explicit_name && !std::strcmp(explicit_name, NAMES[i])) return (Matter)i;
    Matter found = otherwise;
    if (!find_word(lowered(material), &found)) find_word(lowered(name), &found);
    return found;
}

Matter matter_of_pair(Matter a, Matter b) {
    for (Matter soft : { Matter::SNOW, Matter::EARTH })
        if (a == soft || b == soft) return soft;
    for (Matter hard : { Matter::METAL, Matter::WOOD, Matter::RUBBER })
        if (a == hard || b == hard) return hard;
    return Matter::STONE;
}

}  // namespace daigame

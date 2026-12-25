#include "font_cache.hpp"

#include "paths.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace daifilm {
namespace {

// A title that grows asks for a new size every picture; past this the oldest work is thrown away.
const size_t MOST_FONTS = 96;
const float SIZE_STEPS = 4;     // per pixel: fine enough that a growing title does not stutter

}  // namespace

const dai_font *FontCache::get(const std::string &font, float pixels, const std::set<uint32_t> &letters,
                               std::string *error) {
    const float size = std::max(2.0f, std::round(pixels * SIZE_STEPS) / SIZE_STEPS);
    std::string key = font + "|" + std::to_string(size) + "|";
    std::vector<uint32_t> ranges;
    for (uint32_t cp : letters) {
        key += std::to_string(cp) + ",";
        ranges.push_back(cp);
        ranges.push_back(cp);
    }
    const auto found = fonts_.find(key);
    if (found != fonts_.end()) return found->second.get();
    const char *system = font.empty() ? dai_font_ui_path() : nullptr;
    if (font.empty() && !system) {
        *error = "no system font for titles: name one with font= (or set DAI_FONT)";
        return nullptr;
    }
    const std::string path = font.empty() ? system : in_project(project_, font);
    char why[256] = { 0 };
    dai_font *loaded = dai_font_load(path.c_str(), size, ranges.data(), (uint32_t)(ranges.size() / 2), why, sizeof(why));
    if (!loaded) {
        *error = "font " + path + ": " + why;
        return nullptr;
    }
    if (fonts_.size() >= MOST_FONTS) fonts_.clear();
    fonts_[key].reset(loaded);
    return loaded;
}

}  // namespace daifilm

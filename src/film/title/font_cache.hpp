// The fonts of the titles, loaded at the exact size and for the letters needed.
#ifndef DAI_FILM_TITLE_FONT_CACHE_HPP
#define DAI_FILM_TITLE_FONT_CACHE_HPP

#include "dai_font.h"

#include <map>
#include <memory>
#include <set>
#include <string>

namespace daifilm {

class FontCache {
public:
    explicit FontCache(const std::string &project) : project_(project) {}

    // `font` is a path in the project, "" the system's UI font. The result holds
    // until the next call; null with a reason.
    const dai_font *get(const std::string &font, float pixels, const std::set<uint32_t> &letters,
                        std::string *error);

private:
    struct Free {
        void operator()(dai_font *f) const { dai_font_free(f); }
    };
    std::string project_;
    std::map<std::string, std::unique_ptr<dai_font, Free>> fonts_;
};

}  // namespace daifilm

#endif

#include "library.hpp"

namespace daitex {

const std::vector<Template> &templates() {
    static const std::vector<Template> list = {
        { "dragon_scales", "Overlapping keeled scales, tips towards +v",
#include "library/dragon_scales.inc"
        },
        { "mossy_rock", "Cracked stone, moss filling the hollows",
#include "library/mossy_rock.inc"
        },
        { "bark", "Conifer bark, fissures along v",
#include "library/bark.inc"
        },
        { "needles", "Dense conifer foliage, tips towards +v",
#include "library/needles.inc"
        },
        { "forest_soil", "Crumbly earth with pebbles and fallen needles",
#include "library/forest_soil.inc"
        },
        { "rust", "Painted steel, rust eating through, bare metal at the chips",
#include "library/rust.inc"
        },
    };
    return list;
}

const Template *find_template(const std::string &name) {
    for (const Template &t : templates()) if (name == t.name) return &t;
    return nullptr;
}

bool load_reference(const std::string &ref, const std::string &base_dir, Graph *g, std::string *err) {
    const std::string extension = ".daitex";
    const bool is_path = ref.size() > extension.size() &&
                         ref.compare(ref.size() - extension.size(), extension.size(), extension) == 0;
    if (is_path) {
        const bool absolute = ref[0] == '/' || (ref.size() > 1 && ref[1] == ':');
        return parse_file((absolute || base_dir.empty() ? ref : base_dir + "/" + ref).c_str(), g, err);
    }
    if (const Template *t = find_template(ref)) return parse(t->text, g, err);
    std::string known;
    for (const Template &t : templates()) known += (known.empty() ? "" : ", ") + std::string(t.name);
    if (err) *err = "no texture \"" + ref + "\": give a .daitex path or one of " + known;
    return false;
}

} // namespace daitex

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
        { "grit", "Close-up grain for rock, soil and concrete; a detail map",
#include "library/grit.inc"
        },
        { "rust", "Painted steel, rust eating through, bare metal at the chips",
#include "library/rust.inc"
        },
        { "rust_crust", "Rust alone, orange dust over dark crust",
#include "library/rust_crust.inc"
        },
        { "flakes", "A grey picture for masks: the order in which paint comes off, dark first",
#include "library/flakes.inc"
        },
        { "blood", "A mark: dried blood, thrown and running down",
#include "library/blood.inc"
        },
        { "rust_run", "A mark: rust washed down from a joint or a screw",
#include "library/rust_run.inc"
        },
        { "slime_streak", "A mark: black slime that slid down and left a film",
#include "library/slime_streak.inc"
        },
        { "footprint", "A mark: the wet print of a right boot, toes up",
#include "library/footprint.inc"
        },
        { "crack", "A mark: a crack branching through paint or concrete",
#include "library/crack.inc"
        },
        { "grime", "A mark: old oil and dust, thick in the middle",
#include "library/grime.inc"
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
        return parse_file(path_in(base_dir, ref).c_str(), g, err);
    }
    if (const Template *t = find_template(ref)) return parse(t->text, g, err);
    std::string known;
    for (const Template &t : templates()) known += (known.empty() ? "" : ", ") + std::string(t.name);
    if (err) *err = "no texture \"" + ref + "\": give a .daitex path or one of " + known;
    return false;
}

} // namespace daitex

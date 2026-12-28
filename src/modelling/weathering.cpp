#include "weathering.hpp"

#include <algorithm>
#include <cstring>

namespace daimodel {

namespace {

struct Preset {
    const char *name, *layers;
};

const Preset PRESETS[] = {
    { "rust",
#include "weathering/rust.inc"
    },
    { "wet",
#include "weathering/wet.inc"
    },
    { "oil",
#include "weathering/oil.inc"
    },
};

} // namespace

bool open_weathering(const std::string &name, daijson::Document &out, std::string *err) {
    std::string known;
    for (const Preset &p : PRESETS) {
        if (name == p.name) return out.parse(p.layers, std::strlen(p.layers), err);
        known += std::string(known.empty() ? "" : ", ") + p.name;
    }
    return fail(err, "\"weathered\" goes \"with\" one of " + known + ", not \"" + name + "\"");
}

void weather(Layer &layer, double amount, double size, uint32_t seed) {
    Worn &w = layer.mask.worn;
    for (Worn::Source *s : { &w.joints, &w.edges, &w.foot }) {
        s->amount *= amount;
        s->reach *= size;
    }
    w.joints.reach = std::min(w.joints.reach, Form::kReach);
    w.edges.reach = std::min(w.edges.reach, Form::kReach);
    w.runs *= amount;
    w.everywhere *= amount;
    w.style.length *= size;
    w.style.width *= size;
    w.style.spacing *= size;
    w.luck.patch *= size;
    w.luck.seed += seed;
    w.style.seed += seed;
    w.style.luck = w.luck;
    layer.projection.tile *= size;
    layer.mask.pieces.projection.tile *= size;
}

} // namespace daimodel

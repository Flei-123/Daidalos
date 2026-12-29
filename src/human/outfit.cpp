#include "outfit.hpp"

#include "names.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

using daimodel::Json;
using daimodel::fail;
using daimodel::v3;

namespace {

struct NamedTone { const char *name; Tone tone; };
const NamedTone TONES[] = {
    { "natural", { v3(1, 1, 1), 1, 0.52 } },
    { "weathered", { v3(0.95, 0.85, 0.78), 1.35, 0.58 } },
    { "tanned", { v3(0.9, 0.78, 0.68), 1.05, 0.5 } },
    { "pale", { v3(1.03, 1.03, 1.05), 0.9, 0.52 } },
    { "ruddy", { v3(1.02, 0.88, 0.86), 1.15, 0.5 } },
    { "sick", { v3(0.88, 0.94, 0.8), 1.2, 0.45 } },
    { "dead", { v3(0.72, 0.78, 0.8), 1.4, 0.6 } },
    { "green", { v3(0.5, 0.75, 0.45), 1.3, 0.5 } },
    { "blue", { v3(0.45, 0.62, 0.9), 1.2, 0.5 } },
    { "red", { v3(0.85, 0.35, 0.3), 1.3, 0.5 } },
};

bool read_colour(const Json &v, Choice *out, std::string *err) {
    if (v.type == Json::ARRAY && v.size() == 3) {
        out->colour = daimodel::vector3(&v, out->colour);
        return out->coloured = true;
    }
    std::vector<std::string> known;
    for (const Colour &c : colours()) known.push_back(c.name);
    const Colour *c = find_colour(v.string());
    if (!c) return fail(err, unknown_name("colour", v.string(), known) + ", or give [r,g,b] 0..1");
    out->colour = v3(c->r, c->g, c->b);
    return out->coloured = true;
}

/* "overall", "overall_orange" or { "item": "overall", "color": ... } */
bool read_choice(const Json &v, Kind kind, Choice *out, std::string *err) {
    const std::string name = v.type == Json::OBJECT ? daimodel::text(v, "item") : v.string();
    if (name == "none") return true;
    out->item = find_item(kind, name);
    const size_t last = name.rfind('_');
    if (!out->item && last != std::string::npos) {
        const Colour *c = find_colour(name.substr(last + 1));
        if (c) out->item = find_item(kind, name.substr(0, last));
        if (out->item) { out->coloured = true; out->colour = v3(c->r, c->g, c->b); }
    }
    if (!out->item) return fail(err, unknown_name(kind_name(kind), name, item_names(kind)));
    const Json *colour = v.get("color");
    return colour ? read_colour(*colour, out, err) : true;
}

bool read_one(const Json &human, Kind kind, const char *otherwise, Choice *out, std::string *err) {
    const Json *v = human.get(kind_name(kind));
    if (v) return read_choice(*v, kind, out, err);
    out->item = find_item(kind, otherwise);
    return true;
}

double ramp(double v, double lo, double hi) { return std::max(0.0, std::min(1.0, (v - lo) / (hi - lo))); }

/* The photographs show three ages, three origins and two sexes; a person is a mix. */
std::vector<SkinShare> skin_of(const Build &b) {
    const double middle = ramp(b.age, 25, 45), old = ramp(b.age, 50, 75), all = b.african + b.asian + b.european;
    const struct { const char *name; double share; } ages[] = { { "young", 1 - middle }, { "middle", middle - old }, { "old", old } },
        origins[] = { { "african", b.african / all }, { "asian", b.asian / all }, { "european", b.european / all } },
        sexes[] = { { "male", b.male >= 0.5 ? 1.0 : 0.0 }, { "female", b.male >= 0.5 ? 0.0 : 1.0 } };
    std::vector<SkinShare> out;
    for (const auto &a : ages)
        for (const auto &o : origins)
            for (const auto &s : sexes)
                if (a.share * o.share * s.share > 0.01)
                    out.push_back({ find_item(Kind::SKIN, std::string(a.name) + "_" + o.name + "_" + s.name), a.share * o.share * s.share });
    return out;
}

bool named_skin(const std::string &name, Outfit *out, std::string *err) {
    for (const NamedTone &t : TONES) if (name == t.name) { out->tone = t.tone; return true; }
    if (const Item *item = find_item(Kind::SKIN, name)) { out->skin = { { item, 1 } }; return true; }
    std::vector<std::string> known = tone_names();
    for (const std::string &n : item_names(Kind::SKIN)) known.push_back(n);
    return fail(err, unknown_name("skin", name, known));
}

/* "weathered", "freckles_male" or { "photo", "tone", "tint", "contrast", "roughness" } */
bool read_skin(const Json &human, Outfit *out, std::string *err) {
    if (!read_share(human, "sweat", &out->tone.sweat, err)) return false;
    const Json *v = human.get("skin");
    if (!v) return true;
    if (v->type == Json::STRING) return named_skin(v->str, out, err);
    for (const char *key : { "photo", "tone" })
        if (v->get(key) && !named_skin(daimodel::text(*v, key), out, err)) return false;
    out->tone.tint = daimodel::vector3(*v, "tint", out->tone.tint);
    out->tone.contrast = daimodel::number(*v, "contrast", out->tone.contrast);
    out->tone.roughness = daimodel::number(*v, "roughness", out->tone.roughness);
    return true;
}

V3 usual_hair(const Build &b) {
    const double dark = (b.african + b.asian) / (b.african + b.asian + b.european), grey = ramp(b.age, 42, 78);
    const V3 young = daimodel::lerp(v3(0.27, 0.18, 0.12), v3(0.08, 0.065, 0.06), dark);
    return daimodel::lerp(young, v3(0.66, 0.65, 0.63), grey);
}

/* Hair, beard and brows of a person share one colour; brows are a shade darker. */
bool colour_hair(const Json &human, const Build &b, Outfit *out, std::string *err) {
    Choice hair;
    hair.colour = usual_hair(b);
    const Json *asked = human.get("hair_color");
    if (asked && !read_colour(*asked, &hair, err)) return false;
    for (Choice *c : { &out->hair, &out->beard, &out->brows }) {
        if (c->coloured) continue;
        c->coloured = true;
        c->colour = c == &out->brows ? daimodel::mul(hair.colour, 0.72) : hair.colour;
    }
    const Json *beard = human.get("beard_color");
    return beard ? read_colour(*beard, &out->beard, err) : true;
}

/* Nobody stands there undressed. */
void cover(const Build &b, Outfit *out) {
    unsigned worn = 0;
    for (const Choice &c : out->clothes) worn |= c.item->dresses;
    const bool woman = b.male < 0.5;
    const struct { unsigned part; const char *item; } basics[] = { { TOP, woman ? "tshirt_female" : "tshirt" }, { LEGS, "trousers" } };
    for (const auto &basic : basics) {
        if (worn & basic.part) continue;
        Choice c;
        c.item = find_item(Kind::CLOTHES, basic.item);
        out->clothes.insert(out->clothes.begin(), c);      /* next to the skin */
        out->notes.push_back(std::string("added ") + basic.item + ": the clothes left the body bare there");
    }
}

} // namespace

std::vector<std::string> tone_names() {
    std::vector<std::string> out;
    for (const NamedTone &t : TONES) out.push_back(t.name);
    return out;
}

bool read_outfit(const Json &human, const Build &build, Outfit *out, std::string *err) {
    out->skin = skin_of(build);
    const char *eyes = build.african + build.asian > build.european ? "brown" : "blue_green";
    if (!read_skin(human, out, err) || !read_one(human, Kind::EYES, eyes, &out->eyes, err) ||
        !read_one(human, Kind::TEETH, "even", &out->teeth, err) ||
        !read_one(human, Kind::LASHES, build.male >= 0.5 ? "lashes01" : "lashes02", &out->lashes, err) ||
        !read_one(human, Kind::BROWS, build.male >= 0.5 ? "brows04" : "brows01", &out->brows, err) ||
        !read_one(human, Kind::HAIR, build.male >= 0.5 ? "short02" : "bob01", &out->hair, err) ||
        !read_one(human, Kind::BEARD, "", &out->beard, err))
        return false;
    const Json *clothes = human.get("clothes");
    if (clothes && clothes->type != Json::ARRAY) return fail(err, "human.clothes is a list of names");
    for (size_t i = 0; clothes && i < clothes->size(); ++i) {
        Choice c;
        if (!read_choice(*clothes->at(i), Kind::CLOTHES, &c, err)) return false;
        if (c.item) out->clothes.push_back(c);
    }
    cover(build, out);
    return colour_hair(human, build, out, err);
}

} // namespace daihuman

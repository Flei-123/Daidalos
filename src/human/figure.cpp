#include "complexion.hpp"
#include "figure.hpp"

#include "describe.hpp"
#include "swing.hpp"

#include "backs.hpp"
#include "fringe.hpp"
#include "headwear.hpp"
#include "knit.hpp"
#include "layers.hpp"
#include "library.hpp"
#include "painting.hpp"
#include "sheet.hpp"
#include "under_hat.hpp"
#include "wearing.hpp"

#include <algorithm>

namespace daihuman {

using daimodel::Json;
using daimodel::Material;
using daimodel::Nature;
using daimodel::Picture;
using daimodel::TriMesh;
using daimodel::V3;

namespace {

const double CLOTH = 0.85;
const double BEARD_FRINGE = 0.014;     /* metres */
/* Triangles per side. Some published boots bring 15,000, more than the body. */
const size_t CLOTH_BUDGET = 6000, HAIR_BUDGET = 9000, MOUTH_BUDGET = 1500;
const size_t SMALL_BUDGET = 3000;      /* shoes, glasses: a few hundred pixels when a person is seen whole */

struct Worn {
    Choice  choice;
    Garment garment;
    Sheet   sheet;
};

void use(Bitmap color, Bitmap normal, bool holes, V3 tint, Material *out, std::vector<daimodel::Shine> shine = {}) {
    auto picture = std::make_shared<Picture>();
    picture->width = color.width;
    picture->height = color.height;
    picture->rgba.swap(color.rgba);
    picture->normal_width = normal.width;
    picture->normal_height = normal.height;
    picture->normal.swap(normal.rgba);
    picture->holes = holes;
    picture->tint = tint;
    picture->shine = std::move(shine);
    out->picture = picture;
}

struct Dressed {
    std::vector<Worn> clothes;             /* from the outside in */
    std::vector<bool> covered;             /* per point of the body */
    std::vector<bool> well_covered;        /* the same for other clothes */
    std::vector<V3>   skin;                /* outward_of() it */
};

class Tailor {
public:
    Tailor(Library &library, const Body &body, Figure &out) : library_(library), body_(body), out_(out) {}

    bool read(const Choice &choice, Worn *worn, std::string *err) {
        worn->choice = choice;
        if (!cut_out(*choice.item, &worn->garment, err)) return false;
        if (choice.item->depth) worn->garment.depth = choice.item->depth;
        worn->sheet = sheet_of(body_, worn->garment);
        worn->sheet.stiff = choice.item->dresses & FEET;
        worn->sheet.opaque = !worn->garment.look.see_through;
        return true;
    }

    /* `look` overrides the material the garment came with (the colour of eyes). */
    bool add(const Worn &worn, const std::string &name, Nature nature, const std::vector<bool> *covered, std::string *err) {
        FigurePart part;
        part.name = name;
        part.material.name = name;
        part.material.nature = nature;
        const bool strands = nature == Nature::HAIR, mouth = nature == Nature::MOUTH;
        /* The cornea is clear, the iris behind it is lit. The bake sees the mouth shut: teeth would stay black in an open one. */
        part.shades = !strands && !mouth && nature != Nature::EYE;
        Sheet sheet = worn.sheet;
        if (covered) hide(*covered, &sheet);
        drop_buried(&sheet);
        drop_shreds(worn.sheet, &sheet);
        if (worn.choice.item->kind == Kind::HAIR && sheet.opaque) drop_threads(&sheet);
        if (sheet.quads.empty()) { out_.origin.notes.push_back(name + " is left out: something else covers all of it"); return true; }
        const bool small = (worn.choice.item->dresses & ~unsigned(FEET)) == 0;
        sheet.budget = strands ? HAIR_BUDGET : mouth ? MOUTH_BUDGET : small ? SMALL_BUDGET : CLOTH_BUDGET;
        if (!paint(worn, strands, &part.material, err)) return false;
        part.mesh = to_mesh(body_, sheet);
        const bool closed = mouth || nature == Nature::EYE;
        if (!closed) add_backs(strands ? Backs::STRANDS : worn.garment.look.both_sides ? Backs::ALL : Backs::HEMS, &part.mesh);
        out_.parts.push_back(std::move(part));
        return true;
    }

private:
    /* Published, or made here to fit this body. */
    bool cut_out(const Item &item, Garment *out, std::string *err) {
        if (!item.archive) return make_headwear(body_, item.file, out, err);
        const Archive *archive = library_.archive(item.archive, err);
        return archive && read_garment(*archive, item.file, body_.points.size(), out, err);
    }

    bool pictures(const Worn &worn, Bitmap *color, Bitmap *normal, std::string *err) {
        const Look &look = worn.garment.look;
        if (!worn.choice.item->archive) {
            if (look.knitted) knit(look.tint, color, normal);
            return true;
        }
        const Archive *archive = library_.archive(worn.choice.item->archive, err);
        return archive && (look.color.empty() || read_bitmap(*archive, look.color, color, err)) &&
               (look.normal.empty() || read_bitmap(*archive, look.normal, normal, err));
    }

    bool paint(const Worn &worn, bool strands, Material *out, std::string *err) {
        const Look &look = worn.garment.look;
        out->roughness = look.roughness >= 0 ? look.roughness : worn.choice.item->roughness;
        out->metallic = look.metallic;
        Bitmap color, normal;
        if (!pictures(worn, &color, &normal, err)) return false;
        if (color.empty()) {
            use(Bitmap(), std::move(normal), false, worn.choice.coloured ? worn.choice.colour : look.tint, out);
            return true;
        }
        if (worn.choice.coloured) recolour(worn.choice.colour, strands, worn.garment.mesh, &color);
        if (worn.choice.item->kind == Kind::BEARD) fray(worn.garment.mesh, BEARD_FRINGE, &color);
        if (out->nature == Nature::EYE) calm_iris(&color);
        if (out->nature == Nature::MOUTH) shade_mouth(worn.garment.mesh, &color);
        /* published glasses keep quiet about their lenses */
        const bool holes = (strands || look.see_through || worn.choice.item->dresses == NOTHING) && has_holes(worn.garment.mesh, color);
        use(std::move(color), std::move(normal), holes, daimodel::v3(1, 1, 1), out);
        return true;
    }

    Library &library_;
    const Body &body_;
    Figure &out_;
};

bool in_hand_or_foot(const std::string &joint) {
    for (const char *part : { "wrist", "hand", "thumb", "index", "middle", "ring", "little", "ankle", "toe" })
        if (joint.compare(0, std::string(part).size(), part) == 0) return true;
    return false;
}

/* Where every skin of the body has its forehead, nose and lips. */
std::vector<daimodel::Shine> face_shine() {
    return { { 0.790, 0.517, 0.045, 0.085, 0.86 }, { 0.862, 0.517, 0.030, 0.014, 0.74 }, { 0.909, 0.517, 0.017, 0.027, 0.62 } };
}

/* The iris lies in a hollow behind the cornea, which is not drawn. Its normals are
 * those of the cornea: light glints on the wet ball in front, not in the hollow. */
void round_off(TriMesh *eyes) {
    V3 middle[2] = {};
    double count[2] = {};
    for (const V3 &p : eyes->pos) { middle[p.x > 0] = daimodel::add(middle[p.x > 0], p); count[p.x > 0] += 1; }
    for (size_t i = 0; i < eyes->pos.size(); ++i) {
        const size_t side = eyes->pos[i].x > 0;
        eyes->nrm[i] = daimodel::normalise(daimodel::sub(eyes->pos[i], daimodel::mul(middle[side], 1 / count[side])));
    }
}

ObjMesh worn_body(const Body &body) {
    ObjMesh out;
    out.points = body.points;
    out.uvs = body.pack->uvs;
    out.groups["body"] = body.pack->groups.at("body");
    return out;
}

/* How much of each point the bones of a hand or a foot hold, evened out across the joint. */
std::vector<double> hands_and_feet(const Body &body) {
    const int ROUNDS = 10;
    std::vector<double> held(body.points.size(), 0);
    for (size_t i = 0; i < held.size(); ++i) {
        const daimodel::Weights w = body.rig.weights(body.rig.grips[i]);
        for (size_t k = 0; k < w.joint.size(); ++k)
            if (in_hand_or_foot(body.rig.skeleton.joints[w.joint[k]].name)) held[i] += w.weight[k];
    }
    for (int round = 0; round < ROUNDS; ++round) {
        std::vector<double> sum(held.size(), 0), count(held.size(), 0);
        for (const Quad &q : body.pack->groups.at("body"))
            for (size_t k = 0; k < 4; ++k) { sum[q.v[k]] += held[q.v[(k + 1) % 4]] + held[q.v[(k + 3) % 4]]; count[q.v[k]] += 2; }
        for (size_t i = 0; i < held.size(); ++i) if (count[i] > 0) held[i] = 0.5 * held[i] + 0.5 * sum[i] / count[i];
    }
    return held;
}

bool paint_skin(Library &library, const Body &body, const Outfit &outfit, Material *out, std::string *err) {
    std::vector<float> sum;
    Bitmap normal, one;
    int width = 0, height = 0;
    double taken = 0;
    for (const SkinShare &s : outfit.skin) {
        const Archive *archive = library.archive(s.item->archive, err);
        Look look;
        if (!archive || !read_look(*archive, s.item->file, &look, err)) return false;
        if (!read_bitmap(*archive, look.color, &one, err)) return false;
        if (width && (one.width != width || one.height != height)) continue;
        width = one.width;
        height = one.height;
        mix_in(one, s.share, &sum);
        taken += s.share;
        if (!look.normal.empty() && !read_bitmap(*archive, look.normal, &normal, err)) return false;
    }
    for (float &v : sum) v = float(v / taken);
    Bitmap color = from_sum(sum, width, height);
    calm_palms(worn_body(body), hands_and_feet(body), &color);
    tone(outfit.tone, &color);
    flush_face(worn_body(body), body.rig.skeleton, &color);
    out->name = "skin";
    out->nature = Nature::SKIN;
    out->roughness = outfit.tone.roughness;
    out->moisture = outfit.tone.sweat;
    use(std::move(color), std::move(normal), false, daimodel::v3(1, 1, 1), out, face_shine());
    return true;
}

bool add_body(Library &library, const Body &body, const Outfit &outfit, const Dressed &dressed, Figure &out, std::string *err) {
    FigurePart part;
    part.name = "body";
    if (!paint_skin(library, body, outfit, &part.material, err)) return false;
    Sheet sheet = sheet_of(body, "body");
    hide(dressed.covered, &sheet);
    for (const Worn &w : dressed.clothes)
        if (w.choice.item->dresses & ~unsigned(HEAD)) press_in(w.sheet, body, dressed.skin, &sheet);      /* glasses do not shape a nose */
    sheet.sight = SKIN_MARGIN;
    drop_buried(&sheet);
    part.mesh = to_mesh(body, sheet);
    out.parts.push_back(std::move(part));
    return true;
}

/* The iris is a picture of its own; the eyeball it goes on is always the same. */
bool add_eyes(Library &library, Tailor &tailor, const Outfit &outfit, Figure &out, std::string *err) {
    if (!outfit.eyes.item) return true;
    static const Item BALLS = { "eyes", Kind::EYES, "makehuman_system_assets", "eyes/high-poly/high-poly.mhclo", "", NOTHING, 0.05, "" };
    Worn eyes;
    Choice balls;
    balls.item = &BALLS;
    if (!tailor.read(balls, &eyes, err)) return false;
    const Archive *archive = library.archive(outfit.eyes.item->archive, err);
    eyes.garment.look = Look();
    if (!archive || !read_look(*archive, outfit.eyes.item->file, &eyes.garment.look, err)) return false;
    eyes.garment.look.roughness = BALLS.roughness;
    if (!tailor.add(eyes, "eyes", Nature::EYE, nullptr, err)) return false;
    round_off(&out.parts.back().mesh);
    return true;
}

bool add_small_parts(Tailor &tailor, const Body &body, const Outfit &outfit, const Dressed &dressed, std::string *err) {
    static const Item TONGUE = { "tongue", Kind::TEETH, "makehuman_system_assets", "tongue/tongue01/tongue01.mhclo", "", NOTHING, 0.35, "" };
    Choice tongue;
    tongue.item = &TONGUE;
    tongue.coloured = true;               /* the published one is pink as a sweet */
    tongue.colour = daimodel::v3(0.42, 0.2, 0.19);
    const struct { const Choice &choice; const char *name; Nature nature; } parts[] = {
        { outfit.teeth, "teeth", Nature::MOUTH }, { tongue, "tongue", Nature::MOUTH }, { outfit.lashes, "lashes", Nature::HAIR },
        { outfit.brows, "brows", Nature::HAIR },  { outfit.hair, "hair", Nature::HAIR }, { outfit.beard, "beard", Nature::HAIR },
    };
    for (const auto &p : parts) {
        Worn worn;
        if (!p.choice.item) continue;
        if (!tailor.read(p.choice, &worn, err)) return false;
        const Kind kind = p.choice.item->kind;
        for (const Worn &w : dressed.clothes)
            if ((w.choice.item->dresses & HEAD) && (kind == Kind::HAIR || kind == Kind::BEARD)) press_under(body, w.sheet, &worn.sheet);
        if (!tailor.add(worn, p.name, p.nature, nullptr, err)) return false;
    }
    return true;
}

/* From the outside in: each piece hides what lies under it of the ones further in.
 * Most say nothing about their depth; there the later one in the recipe lies over the
 * earlier one. */
bool add_clothes(Tailor &tailor, const Outfit &outfit, const Body &body, Dressed *out, std::string *err) {
    std::vector<Worn> &clothes = out->clothes;
    clothes.resize(outfit.clothes.size());
    for (size_t i = 0; i < clothes.size(); ++i) if (!tailor.read(outfit.clothes[i], &clothes[i], err)) return false;
    std::reverse(clothes.begin(), clothes.end());
    std::stable_sort(clothes.begin(), clothes.end(), [](const Worn &a, const Worn &b) { return a.garment.depth > b.garment.depth; });
    for (size_t outer = 0; outer < clothes.size(); ++outer)
        for (size_t inner = outer + 1; inner < clothes.size(); ++inner) wear_over(body, &clothes[outer].sheet, &clothes[inner].sheet);
    for (const Worn &w : clothes) {
        if (!tailor.add(w, w.choice.item->name, Nature::CLOTH, &out->well_covered, err)) return false;
        const std::vector<bool> deep = well_covered(w.garment.covers, body.points, CLOTH_MARGIN);
        for (size_t i = 0; i < out->covered.size(); ++i) {
            if (w.garment.covers[i]) out->covered[i] = true;
            if (deep[i]) out->well_covered[i] = true;
        }
    }
    return true;
}

/* The normals of the body and of the forms around it (tights, a skirt) that loose
 * clothes hang on. */
std::vector<V3> outward_of(const Body &body) {
    std::vector<Quad> all;
    for (const auto &group : body.pack->groups) all.insert(all.end(), group.second.begin(), group.second.end());
    return normals_of(body.points, all);
}

/* Soles on the floor: shoes reach below the feet. */
void stand(Figure &figure) {
    double floor = 1e9;
    for (const FigurePart &p : figure.parts) for (const V3 &v : p.mesh.pos) floor = std::min(floor, v.y);
    for (FigurePart &p : figure.parts) for (V3 &v : p.mesh.pos) v.y -= floor;
    for (daimodel::Joint &j : figure.skeleton.joints) j.pos.y -= floor;
}

/* "describe" is filled out to keys; a key the recipe writes itself wins. */
bool expanded(const Json &given, daijson::Document &said, Json &out, std::string *err) {
    out = given;
    const Json *sentence = given.get("describe");
    if (!sentence) return true;
    if (sentence->type != Json::STRING) return daimodel::fail(err, "human.describe is one sentence");
    const std::string text = describe(sentence->str).human;
    if (!said.parse(text.data(), text.size(), err)) return false;
    for (const daijson::Member &m : said.root()->members)
        if (!given.get(m.key.c_str())) out.members.push_back(m);
    return true;
}

} // namespace

bool make_figure(const Json &given, Figure &out, std::string *err) {
    if (given.type != Json::OBJECT) return daimodel::fail(err, "human is an object (docs/PEOPLE.md)");
    daijson::Document said;
    Json merged;
    if (!expanded(given, said, merged, err)) return false;
    const Json &human = merged;
    Person person;
    Outfit outfit;
    if (!read_person(human, &person, err) || !read_outfit(human, person.build, &outfit, err)) return false;
    Library library(daiasset::net_fetch());
    const Pack *pack = library.pack(err);
    Body body;
    if (!pack || !make_body(*pack, person, &body, err)) return false;
    out.skeleton = body.rig.skeleton;
    const Json *seed = human.get("seed");
    out.seed = unsigned((seed ? seed->num() : 0) * 977 + body.height * 1000);
    out.origin.notes = outfit.notes;
    Tailor tailor(library, body, out);
    Dressed dressed;
    dressed.covered.assign(body.points.size(), false);
    dressed.well_covered = dressed.covered;
    dressed.skin = outward_of(body);
    if (!add_clothes(tailor, outfit, body, &dressed, err) || !add_body(library, body, outfit, dressed, out, err) ||
        !add_eyes(library, tailor, outfit, out, err) || !add_small_parts(tailor, body, outfit, dressed, err))
        return false;
    stand(out);
    add_swing_chains(out);
    out.origin.archives = library.used();
    return true;
}

void join(Figure &figure, const Json *materials, daimodel::Recipe &out) {
    out.origin = figure.origin;
    out.people = std::make_shared<std::vector<daimodel::Piece>>();
    for (FigurePart &part : figure.parts) {
        const std::string name = part.material.name;
        const auto own = out.materials.find(name);
        if (own != out.materials.end()) {
            part.material.layers = own->second.layers;
            const Json *said = materials ? materials->get(name.c_str()) : nullptr;
            if (said && said->get("roughness")) part.material.roughness = own->second.roughness;
        }
        out.materials[name] = part.material;
        daimodel::Piece piece;
        piece.part = part.name;
        piece.material = &out.materials[name];
        piece.shades = part.shades;
        piece.low = piece.high = std::move(part.mesh);
        out.people->push_back(std::move(piece));
    }
}

} // namespace daihuman

// human.*: what people can be made of, and one picture that shows all of a person.
#include "../contact_sheet.hpp"
#include "../face_order.hpp"
#include "../model_stage.hpp"
#include "../registry.hpp"
#include "../session.hpp"

#include "human/catalogue.hpp"
#include "human/describe.hpp"
#include "human/names.hpp"
#include "human/outfit.hpp"
#include "human/sliders.hpp"

namespace daiagent {
namespace {

const int DEFAULT_WIDTH = 480, DEFAULT_HEIGHT = 640, MIN_EDGE = 64, MAX_EDGE = 2048;
const int COLUMNS = 6;
const float FACE_RADIUS = 0.165f, HAND_RADIUS = 0.13f;         // metres
const float EYES_TO_FACE = 0.035f;                             // the middle of a face is that much below its eyes
const char *const SHOWN_EXPRESSIONS[] = { "happy", "sad", "angry", "afraid", "disgusted", "surprised" };

Json about(const std::string &name, const std::string &text) {
    return Json::object().set("name", name).set("about", text);
}

Json range(const char *name, double low, double high, const char *text) {
    return about(name, text).set("from", low).set("to", high);
}

Json large_sliders() {
    Json out = Json::array();
    out.push(range("age", daihuman::YOUNGEST, daihuman::OLDEST, "years; everybody is an adult"));
    out.push(about("gender", "male, female, or 0 (woman) .. 1 (man)"));
    out.push(range("height", 1.2, 2.6, "metres; left out = what the other sliders make of it"));
    out.push(range("muscle", 0, 1, "0.5 is average"));
    out.push(range("weight", 0, 1, "0.5 is average"));
    out.push(range("proportions", 0, 1, "uneven to ideal"));
    out.push(about("seed", "any whole number: small features of its own for every face slider the recipe leaves out"));
    out.push(range("sweat", 0, 1, "0 dry .. 1 dripping"));
    out.push(range("bust", 0, 1, "0.5 is average"));
    out.push(about("ancestry", "african, asian, european, or a mixture: {\"asian\":2,\"european\":1}"));
    return out;
}

Json fine_sliders(const std::vector<daihuman::Slider> &sliders) {
    Json out = Json::array();
    for (const daihuman::Slider &s : sliders) out.push(range(s.name, s.low(), 1, s.about));
    return out;
}

Json items(daihuman::Kind kind) {
    Json out = Json::array();
    for (const daihuman::Item &item : daihuman::catalogue()) {
        if (item.kind != kind) continue;
        Json one = about(item.name, item.about);
        if (*item.fits) one.set("fits", item.fits);
        out.push(one);
    }
    return out;
}

Json skins() {
    Json out = items(daihuman::Kind::SKIN);
    for (const std::string &tone : daihuman::tone_names()) out.push(about(tone, "tone, on the skin that fits age and ancestry"));
    return out;
}

Json colours() {
    Json out = Json::array();
    for (const daihuman::Colour &c : daihuman::colours()) out.push(c.name);
    return out;
}

Json channels() {
    Json out = Json::array();
    for (size_t i = 0; i < DAI_FACE_CHANNEL_COUNT; ++i) out.push(daiface::channel_name(i));
    return out;
}

Json expressions() {
    Json out = Json::array();
    for (const std::string &name : daiface::expression_names()) out.push(name);
    return out;
}

struct Section { const char *name; Json (*list)(); };

const Section SECTIONS[] = {
    { "person", large_sliders },
    { "face", [] { return fine_sliders(daihuman::face_sliders()); } },
    { "body", [] { return fine_sliders(daihuman::body_sliders()); } },
    { "creature", [] { return fine_sliders(daihuman::creature_sliders()); } },
    { "skin", skins },
    { "eyes", [] { return items(daihuman::Kind::EYES); } },
    { "hair", [] { return items(daihuman::Kind::HAIR); } },
    { "beard", [] { return items(daihuman::Kind::BEARD); } },
    { "brows", [] { return items(daihuman::Kind::BROWS); } },
    { "clothes", [] { return items(daihuman::Kind::CLOTHES); } },
    { "colours", colours },
    { "expressions", expressions },
    { "channels", channels },
};

Result human_options(const Args &args) {
    const std::string kind = args.str("kind");
    Json out = Json::object();
    std::vector<std::string> known;
    for (const Section &s : SECTIONS) {
        known.push_back(s.name);
        if (kind.empty() || kind == s.name) out.set(s.name, s.list());
    }
    for (const std::string &name : known) if (kind.empty() || kind == name) return Result::success(out);
    return Result::fail(code::NOT_FOUND, daihuman::unknown_name("kind", kind, known));
}

Result human_describe(const Args &args) {
    const daihuman::Description said = daihuman::describe(args.str("text"));
    Json ignored = Json::array();
    for (const std::string &word : said.ignored) ignored.push(word);
    return Result::success(Json::object().set("human", Json::raw(said.human)).set("ignored", ignored));
}

struct Tile { const char *joint; float radius; StageShot shot; };

std::vector<Tile> tiles() {
    std::vector<Tile> out = {
        { nullptr, 0, { 0, 4, -1, 0 } },             { nullptr, 0, { 40, 4, -1, 0 } },
        { nullptr, 0, { 90, 4, -1, 0 } },            { "eye_l", FACE_RADIUS, { 0, 2, -1, 0 } },
        { "eye_l", FACE_RADIUS, { 50, 2, -1, 0 } },  { "hand_l", HAND_RADIUS, { 60, 10, -1, 0 } },
    };
    for (const char *name : SHOWN_EXPRESSIONS) {
        Tile tile{ "eye_l", FACE_RADIUS, { 15, 2, -1, 0 } };
        tile.shot.face.expression = name;
        out.push_back(tile);
    }
    for (Tile &tile : out) tile.shot.face.life = 0;
    return out;
}

bool aim(ModelStage &stage, const Tile &tile) {
    if (!tile.joint) return stage.whole(), true;
    dai_vec3 at{};
    if (!daiface::joint_place(stage.model(), tile.joint, &at)) return false;
    // an eye is beside and in front of the middle of the head
    if (tile.radius == FACE_RADIUS) at = { 0, at.y - EYES_TO_FACE, at.z - EYES_TO_FACE };
    stage.focus(at, tile.radius);
    return true;
}

Result human_sheet(const Args &args) {
    const int width = args.integer("width", DEFAULT_WIDTH), height = args.integer("height", DEFAULT_HEIGHT);
    if (width < MIN_EDGE || height < MIN_EDGE || width > MAX_EDGE || height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 64..2048");
    ModelStage stage;
    std::string error;
    if (!stage.open(args.str("model"), width, height, &error)) return Result::fail(code::RENDER, error);
    if (!stage.set_effects(args.str("effects"), &error))
        return Result::fail(code::BAD_PARAM, error + " (names: docs/RENDERING.md)");
    const std::vector<Tile> all = tiles();
    ContactSheet sheet(stage.width(), stage.height(), all.size(), COLUMNS);
    std::vector<uint8_t> picture;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!aim(stage, all[i])) return Result::fail(code::NOT_FOUND, std::string("no joint '") + all[i].joint + "': is this a person?");
        if (!stage.draw(all[i].shot, picture)) return Result::fail(code::RENDER, "cannot read the picture back");
        sheet.place(i, picture);
    }
    if (!sheet.write(args.str("out"))) return Result::fail(code::IO, "cannot write " + args.str("out"));
    return Result::success(Json::object().set("image", args.str("out")).set("pictures", (int)all.size()));
}

void register_human_commands() {
    add_command({ "human.options",
                  "Everything the key \"human\" of a model recipe takes: sliders with their range, skins, hair, clothes, expressions.",
                  { { "kind", STRING, false, "only one list: person, face, body, creature, skin, eyes, hair, beard, brows, clothes, colours, expressions, channels" } },
                  human_options });
    add_command({ "human.describe",
                  "One sentence (English or German) as the key \"human\" of a recipe, and the words it did not understand.",
                  { { "text", STRING, true, "e.g. an old woman with a white bun, glasses and a green sweater" } },
                  human_describe });
    add_command({ "human.sheet",
                  "Photographs a person from model.build: front, three-quarter, side, face, hand and six expressions in one PNG.",
                  { { "model", STRING, true, ".glb file" },
                    { "out", STRING, true, "PNG file to write" },
                    { "width", INTEGER, false, "pixels per picture (default 480)" },
                    { "height", INTEGER, false, "pixels per picture (default 640)" },
                    effects_param() },
                  human_sheet, true });
}

DAI_COMMAND_MODULE(register_human_commands)

}  // namespace
}  // namespace daiagent

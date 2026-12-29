// motion.* - the motion library on figures. See docs/MOTION.md.
#include "../../dai_temp_dir.hpp"
#include "../contact_sheet.hpp"
#include "../model_stage.hpp"
#include "../registry.hpp"
#include "../text_file.hpp"

#include "dai_modelling.h"
#include "../../motion/api.hpp"
#include "../../motion/search.hpp"


namespace daiagent {
namespace {

const int DEFAULT_LIMIT = 8, DEFAULT_FRAMES = 8, MAX_FRAMES = 64, DEFAULT_TILE = 320;
const int MIN_EDGE = 64, MAX_EDGE = 2048;
const float VIEW_YAW = 35, VIEW_PITCH = 8;
const char *const MANNEQUIN = "assets/motion/mannequin.json";

Json entry_json(const daimotion::Entry &e) {
    Json out = Json::object();
    out.set("name", e.name).set("duration", e.duration).set("loop", e.loop).set("speed_hip_heights", e.speed)
       .set("words", e.words_en).set("words_de", e.words_de).set("source", e.source).set("license", e.license);
    if (!e.text.empty()) out.set("prompt", e.text);
    return out;
}

Result motion_find(const Args &args) {
    const std::vector<daimotion::Entry> all = daimotion::library();
    Json hits = Json::array();
    for (const daimotion::Entry &e : daimotion::search(all, args.str("query"), args.integer("limit", DEFAULT_LIMIT))) {
        Json hit = Json::object();
        hit.set("name", e.name).set("duration", e.duration).set("loop", e.loop).set("words", e.words_en);
        hits.push(hit);
    }
    Json out = Json::object();
    out.set("motions", hits).set("library", static_cast<int>(all.size()));
    return Result::success(out);
}

Result motion_info(const Args &args) {
    for (const daimotion::Entry &e : daimotion::library())
        if (e.name == args.str("name")) return Result::success(entry_json(e));
    return Result::fail(code::NOT_FOUND, "no motion named '" + args.str("name") + "' (motion.find lists them)");
}

Json applied_json(const daimotion::Applied &a) {
    Json out = Json::object(), speed = Json::array(), quality = Json::object();
    speed.push(a.speed_x).push(a.speed_z);
    quality.set("foot_slide_cm", a.quality.slide_cm).set("foot_below_floor_cm", a.quality.sink_cm)
           .set("loop_jump_cm", a.quality.loop_jump_cm);
    out.set("clip", a.clip).set("motion", a.motion).set("duration", a.duration).set("loop", a.loop)
       .set("speed_m_s", speed).set("quality", quality);
    return out;
}

Result motion_apply(const Args &args) {
    std::vector<daimotion::Applied> report;
    std::string error;
    if (!daimotion::apply_to_glb(args.str("model"), *args.raw("clips"), args.str("out"), report, &error))
        return Result::fail(code::BAD_PARAM, error);
    Json clips = Json::array();
    for (const daimotion::Applied &a : report) clips.push(applied_json(a));
    Json out = Json::object();
    out.set("out", args.str("out")).set("clips", clips);
    return Result::success(out);
}

/* Without a figure of its own a motion is shown on the shipped mannequin. */
bool mannequin(const std::string &glb, std::string *error) {
    std::string recipe;
    const char *named = std::getenv("DAI_MOTION_DIR");
    const std::string path = named ? std::string(named) + "/mannequin.json" : MANNEQUIN;
    if (!read_text(path, &recipe)) { *error = "no model given and " + path + " is not there"; return false; }
    char why[512] = { 0 };
    char *report = nullptr;
    if (dai_modelling_build(recipe.c_str(), recipe.size(), parent_dir(path).c_str(), glb.c_str(), &report, why,
                            sizeof(why)) != DAI_OK) {
        *error = why;
        return false;
    }
    dai_modelling_free(report);
    return true;
}

Result photograph(const std::string &glb, const Args &args, const daimotion::Applied &clip) {
    const int width = args.integer("width", DEFAULT_TILE), height = args.integer("height", DEFAULT_TILE);
    const int frames = args.integer("frames", DEFAULT_FRAMES);
    if (frames < 1 || frames > MAX_FRAMES || width < MIN_EDGE || height < MIN_EDGE || width > MAX_EDGE ||
        height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "frames 1..64, width and height 64..2048");
    ModelStage stage;
    std::string error;
    if (!stage.open(glb, width, height, &error)) return Result::fail(code::RENDER, error);
    int index = -1;
    for (uint32_t i = 0; i < dai_model_animation_count(stage.model()); ++i)
        if (clip.clip == dai_model_animation_at(stage.model(), i).name) index = static_cast<int>(i);
    if (index < 0) return Result::fail(code::RENDER, "the importer lost the clip");
    ContactSheet sheet(stage.width(), stage.height(), frames, args.integer("columns", 4));
    std::vector<uint8_t> tile;
    for (int f = 0; f < frames; ++f) {
        const float time = static_cast<float>(clip.duration * f / frames);
        if (!clip.path.empty()) {
            const daimotion::V3 &at = clip.path[(clip.path.size() - 1) * f / frames];
            stage.follow(static_cast<float>(at.x), static_cast<float>(at.z));
        }
        if (!stage.draw({ static_cast<float>(args.num("yaw", VIEW_YAW)), VIEW_PITCH, index, time }, tile))
            return Result::fail(code::RENDER, "cannot read the picture back");
        sheet.place(f, tile);
    }
    if (!sheet.write(args.str("out"))) return Result::fail(code::IO, "cannot write " + args.str("out"));
    Json out = applied_json(clip);
    out.set("image", args.str("out")).set("pictures", frames);
    return Result::success(out);
}

Result motion_render(const Args &args) {
    const dai::TempDir work("dai-motion-render-");
    if (!work.ok()) return Result::fail(code::IO, "no temporary folder");
    const std::string scratch = work.file("figure.glb");
    std::string error, model = args.str("model");
    if (model.empty()) {
        if (!mannequin(scratch, &error)) return Result::fail(code::IO, error);
        model = scratch;
    }
    const std::string name = args.str("motion");
    daijson::Document doc;
    const std::string list = Json::array().push(name).dump();
    if (!doc.parse(list.c_str(), list.size(), &error)) return Result::fail(code::BAD_PARAM, error);
    std::vector<daimotion::Applied> report;
    if (!daimotion::apply_to_glb(model, *doc.root(), scratch, report, &error))
        return Result::fail(code::BAD_PARAM, error);
    return photograph(scratch, args, report.front());
}

void register_motion_commands() {
    add_command({ "motion.find", "Finds motions of the library by German or English words.",
                  { { "query", STRING, true, "what the figure does" },
                    { "limit", INTEGER, false, "how many (default 8)" } },
                  motion_find });
    add_command({ "motion.info", "Duration, loop, speed, source and licence of one motion.",
                  { { "name", STRING, true, "motion name" } }, motion_info });
    add_command({ "motion.apply",
                  "Puts library motions on any biped .glb and reports speed, foot slide and loop seam.",
                  { { "model", STRING, true, ".glb with a skeleton" },
                    { "clips", ARRAY, true, "names, or {name, motion, mirror, from, to}" },
                    { "out", STRING, true, ".glb to write (may be the model)" } },
                  motion_apply, true });
    add_command({ "motion.render", "A strip of pictures of one motion on a figure.",
                  { { "motion", STRING, true, "motion name" },
                    { "out", STRING, true, "PNG to write" },
                    { "model", STRING, false, ".glb figure (default: the mannequin)" },
                    { "frames", INTEGER, false, "pictures (default 8)" },
                    { "columns", INTEGER, false, "pictures per row (default 4)" },
                    { "width", INTEGER, false, "pixels per picture (default 320)" },
                    { "height", INTEGER, false, "pixels per picture (default 320)" },
                    { "yaw", NUMBER, false, "camera turn in degrees (default 35)" } },
                  motion_render, true });
}

DAI_COMMAND_MODULE(register_motion_commands)

}  // namespace
}  // namespace daiagent

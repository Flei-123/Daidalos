// film.* - a film from one text file (docs/FILM.md).
#include "../contact_sheet.hpp"
#include "../session.hpp"
#include "../sim_input.hpp"
#include "../text_file.hpp"

#include "check.hpp"
#include "direction/guides.hpp"
#include "export.hpp"
#include "parse.hpp"
#include "projector.hpp"
#include "speech.hpp"

#include <algorithm>
#include <cstdio>

namespace daiagent {
namespace {

const int DEFAULT_TILE_WIDTH = 384, DEFAULT_CHECK_WIDTH = 480;
const int MAX_SHEET_SHOTS = 40;

struct Opened {
    daifilm::Film film;
    SceneRef ref;
};

// The film file of the arguments, with what they change about it.
Result open_film(const Args &args, Opened *out) {
    Result result = resolve_scene(args, &out->ref);
    if (!result.ok) return result;
    const std::string name = args.str("film");
    const bool rooted = !name.empty() && (name[0] == '/' || (name.size() > 1 && name[1] == ':'));
    const std::string path = rooted ? name : out->ref.project + "/" + name;
    std::string text, error;
    if (!read_text(path, &text)) return Result::fail(code::NOT_FOUND, "no film file " + path);
    daifilm::Film &film = out->film;
    if (!daifilm::parse_film(text, &film, &error) || !daifilm::let_speak(&film, out->ref.project, &error))
        return Result::fail(code::BAD_PARAM, name + " " + error);
    film.width = args.integer("width", film.width);
    film.height = args.integer("height", film.height);
    film.samples = args.integer("samples", film.samples);
    film.shutter = args.num("shutter", film.shutter);
    if (args.has("effects")) film.effects += " " + args.str("effects");
    if (film.width < 16 || film.height < 16 || film.width > 4096 || film.height > 4096 || (film.width & 1) ||
        (film.height & 1))
        return Result::fail(code::BAD_PARAM, "width/height: even numbers from 16 to 4096");
    if (film.samples < 1 || film.samples > 64 || film.shutter < 0 || film.shutter > 1)
        return Result::fail(code::BAD_PARAM, "samples 1..64, shutter 0..1");
    return Result();
}

// A game of its own for the film, in pictures of this size. It is stopped
// afterwards: a film leaves the scenes it wrote into behind.
Result with_renderer(Opened &film, int width, int height, Result (*work)(Opened &, const Args &), const Args &args) {
    film.film.width = width;
    film.film.height = height;
    // footage shots have none; a film of footage alone keeps the project's default scene
    for (const daifilm::Shot &shot : film.film.shots)
        if (!shot.scene.empty()) {
            film.ref.scene = shot.scene;
            break;
        }
    const bool fine_light = true;
    Result result = start_session(film.ref, 1, (uint32_t)width, (uint32_t)height, std::string(), false, fine_light);
    if (result.ok && !daigame::renderer()) result = Result::fail(code::RENDER, session().render_error);
    if (result.ok) result = work(film, args);
    stop_session();
    return result;
}

Json shot_json(const daifilm::Shot &shot) {
    Json out = Json::object();
    out.set("name", shot.name).set("start", shot.start).set("end", shot.end);
    if (shot.footage) out.set("footage", shot.footage->file);
    else out.set("scene", shot.scene);
    return out;
}

Json speech_json(const daifilm::Speech &line) {
    Json out = Json::object();
    return out.set("line", line.line).set("by", line.speaker).set("voice", line.voice).set("start", line.start)
              .set("seconds", line.seconds).set("lang", line.lang).set("text", line.text);
}

Result film_info(const Args &args) {
    Opened film;
    Result result = open_film(args, &film);
    if (!result.ok) return result;
    Json shots = Json::array();
    for (const daifilm::Shot &shot : film.film.shots) shots.push(shot_json(shot));
    Json speeches = Json::array();
    for (const daifilm::Speech &line : film.film.speeches) speeches.push(speech_json(line));
    Json out = Json::object();
    out.set("seconds", film.film.duration()).set("pictures", film.film.pictures()).set("fps", film.film.fps)
       .set("width", film.film.width).set("height", film.film.height).set("shots", shots)
       .set("speeches", speeches);
    return Result::success(out);
}

// Milliseconds per picture, to see what a film waits for.
Json spent_json(const daifilm::Spent &spent, int pictures) {
    const double per_picture = 1000.0 / std::max(1, pictures);
    Json gpu = Json::object();
    double worked = 0;
    for (const daifilm::Spent::Pass &p : spent.gpu) {
        gpu.set(p.name.c_str(), p.seconds * per_picture);
        worked += p.seconds;
    }
    Json out = Json::object();
    out.set("play", spent.play * per_picture).set("draw", spent.draw * per_picture)
       .set("fetch", spent.fetch * per_picture)
       .set("finish", spent.finish * per_picture).set("encode", spent.encode * per_picture)
       .set("gpu", worked * per_picture).set("gpu_passes", gpu);
    return out;
}

Result render_work(Opened &film, const Args &args) {
    daifilm::Export what;
    what.project = film.ref.project;
    what.out = args.str("out");
    what.from = args.num("from", 0);
    what.to = args.num("to", -1);
    if (args.has("shot")) {
        const std::string wanted = args.str("shot");
        const auto found = std::find_if(film.film.shots.begin(), film.film.shots.end(),
                                        [&](const daifilm::Shot &s) { return s.name == wanted; });
        if (found == film.film.shots.end()) return Result::fail(code::NOT_FOUND, "the film has no shot " + wanted);
        what.from = found->start;
        what.to = found->end;
    }
    daifilm::ExportReport report;
    std::string error;
    if (!daifilm::export_film(film.film, what, &report, &error)) return Result::fail(code::RENDER, error);
    Json out = Json::object();
    out.set("video", what.out).set("pictures", report.pictures).set("seconds", report.seconds)
       .set("ms_per_picture", report.picture_ms).set("spent_ms", spent_json(report.spent, report.pictures))
       .set("device", dai_render_device_name(daigame::renderer()));
    if (report.sound_peak >= 0) out.set("sound_peak", report.sound_peak).set("loudness_lufs", report.loudness);
    out.set("errors", new_errors());
    return Result::success(out);
}

Result film_render(const Args &args) {
    Opened film;
    Result result = open_film(args, &film);
    if (!result.ok) return result;
    return with_renderer(film, film.film.width, film.film.height, render_work, args);
}

// One row per shot: its first, middle and last picture.
Result sheet_work(Opened &film, const Args &args) {
    daifilm::Stage stage(film.film);
    std::string error;
    if (!stage.check_names(&error)) return Result::fail(code::BAD_PARAM, error);
    dai_renderer *r = daigame::renderer();
    ContactSheet sheet(dai_render_width(r), dai_render_height(r), film.film.shots.size() * 3, 3);
    daifilm::Projector projector(film.film, stage, film.ref.project);
    if (!projector.screens().open_all(&error) || !projector.titles().open_all(&error))
        return Result::fail(code::BAD_PARAM, error);
    daifilm::Picture picture;
    std::vector<uint8_t> tile(sheet.tile_bytes(), 255);
    Json shots = Json::array();
    for (size_t i = 0; i < film.film.shots.size(); ++i) {
        const daifilm::Shot &shot = film.film.shots[i];
        const double times[3] = { shot.start, (shot.start + shot.end) / 2, shot.end - 1.0 / film.film.fps };
        for (int k = 0; k < 3; ++k) {
            char label[96];
            std::snprintf(label, sizeof(label), "%s  %.2f s", shot.name.c_str(), times[k]);
            if (!projector.still(shot, times[k], label, &picture, &error)) return Result::fail(code::RENDER, error);
            daifilm::Moment moment;
            if (args.flag("guides", false)) {
                if (!stage.show(shot, times[k], &moment, &error)) return Result::fail(code::RENDER, error);
                daifilm::direction::draw_guides(picture, (int)dai_render_width(r), (int)dai_render_height(r), shot,
                                                moment);
            }
            for (size_t p = 0; p * 3 < picture.size(); ++p)
                std::copy(&picture[p * 3], &picture[p * 3] + 3, &tile[p * 4]);
            sheet.place(i * 3 + k, tile);
        }
        shots.push(shot_json(shot));
    }
    projector.release();
    const std::string out_path = args.str("out");
    if (!sheet.write(out_path)) return Result::fail(code::IO, "cannot write " + out_path);
    Json out = Json::object();
    out.set("image", out_path).set("shots", shots).set("errors", new_errors());
    return Result::success(out);
}

Result film_sheet(const Args &args) {
    Opened film;
    Result result = open_film(args, &film);
    if (!result.ok) return result;
    if ((int)film.film.shots.size() > MAX_SHEET_SHOTS)
        return Result::fail(code::BAD_PARAM, "a sheet holds 40 shots");
    const int width = std::max(64, args.integer("tile", DEFAULT_TILE_WIDTH)) & ~1;
    const int height = std::max(36, width * film.film.height / film.film.width) & ~1;
    return with_renderer(film, width, height, sheet_work, args);
}

Json point_json(dai_vec3 p) {
    Json out = Json::array();
    out.push(p.x);
    out.push(p.y);
    out.push(p.z);
    return out;
}

Json feet_json(const std::vector<daifilm::FootTrack> &tracks) {
    Json list = Json::array();
    for (const daifilm::FootTrack &t : tracks) {
        Json samples = Json::array();
        for (const daifilm::FootSample &s : t.samples) {
            Json one = Json::array();
            one.push(s.time);
            one.push(point_json(s.node));
            one.push(point_json(s.joint));
            samples.push(one);
        }
        Json one = Json::object();
        one.set("shot", t.shot).set("who", t.who).set("joint", t.joint).set("samples", samples);
        list.push(one);
    }
    return list;
}

Result check_work(Opened &film, const Args &args) {
    std::vector<daifilm::Finding> findings;
    std::string error;
    const int every = std::max(0, args.integer("every", 1));
    std::vector<daifilm::FootTrack> feet;
    const bool wants_feet = args.flag("feet", false);
    if (!daifilm::check_film(film.film, film.ref.project, every, &findings, wants_feet ? &feet : nullptr, &error))
        return Result::fail(code::CHECK_FAILED, error);
    Json list = Json::array();
    for (const daifilm::Finding &f : findings) {
        Json one = Json::object();
        one.set("kind", f.kind).set("shot", f.shot).set("from", f.from).set("to", f.to).set("message", f.message);
        list.push(one);
    }
    Json out = Json::object();
    out.set("clean", findings.empty()).set("findings", list).set("errors", new_errors());
    if (wants_feet) out.set("feet", feet_json(feet));
    return Result::success(out);
}

Result film_check(const Args &args) {
    Opened film;
    Result result = open_film(args, &film);
    if (!result.ok) return result;
    const int width = std::max(160, args.integer("size", DEFAULT_CHECK_WIDTH)) & ~1;
    const int height = std::max(36, width * film.film.height / film.film.width) & ~1;
    return with_renderer(film, width, height, check_work, args);
}

std::vector<Param> film_params() {
    return { { "project", STRING, false, "project folder" },
             { "film", STRING, true, "film file, relative to the project" },
             { "effects", STRING, false, "render effects on top of the film's" } };
}

void register_film_commands() {
    add_command({ "film.info", "Shots and length of a film file, without rendering.", film_params(), film_info });
    add_command({ "film.render", "The film as a video with sound (one run for all of it).",
                  join_params(film_params(), {
                      { "out", STRING, true, "video.mp4, or a folder for PNG pictures and audio.wav" },
                      { "shot", STRING, false, "only this shot" },
                      { "from", NUMBER, false, "only from this second" },
                      { "to", NUMBER, false, "only up to this second" },
                      { "samples", INTEGER, false, "moments averaged per picture: motion blur, clean edges" },
                      { "shutter", NUMBER, false, "0..1, part of a picture's time the shutter is open" },
                      { "width", INTEGER, false, "instead of the film's size" },
                      { "height", INTEGER, false, "instead of the film's size" } }),
                  film_render, true });
    add_command({ "film.sheet", "First, middle and last picture of every shot in one image.",
                  join_params(film_params(), { { "out", STRING, true, "PNG file to write" },
                                               { "guides", BOOLEAN, false, "draw thirds and the subject's box" },
                                               { "tile", INTEGER, false, "width of one picture (384)" } }),
                  film_sheet, true });
    add_command({ "film.check", "Looks for black or burnt pictures, camera in objects, lost subjects, flicker, "
                                "jolts, cuts off the beat, sound of the wrong length, recordings that "
                                "are missing, too short or on no material, and titles outside the "
                                "picture, on top of each other or too short to read.",
                  join_params(film_params(), { { "every", INTEGER, false, "look at every n-th picture (1); 0: three of each shot, quickly" },
                                               { "size", INTEGER, false, "width of the pictures looked at (480)" },
                                               { "feet", BOOLEAN, false, "also the world place of every foot joint in every picture" } }),
                  film_check, false });
}

DAI_COMMAND_MODULE(register_film_commands)

}  // namespace
}  // namespace daiagent

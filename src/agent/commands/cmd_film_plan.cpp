// film.plan - an idea in steps becomes a film file (docs/FILM.md).
#include "../session.hpp"
#include "../text_file.hpp"

#include "direction/plan.hpp"
#include "parse.hpp"

namespace daiagent {
namespace {

std::string in_project(const std::string &project, const std::string &name) {
    const bool rooted = !name.empty() && (name[0] == '/' || (name.size() > 1 && name[1] == ':'));
    return rooted || project.empty() ? name : project + "/" + name;
}

Result film_plan(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    const std::string brief = in_project(ref.project, args.str("brief")), out = in_project(ref.project, args.str("out"));
    std::string text, film_text, error;
    if (!read_text(brief, &text)) return Result::fail(code::NOT_FOUND, "no brief " + brief);
    if (!daifilm::direction::plan_film(text, &film_text, &error))
        return Result::fail(code::BAD_PARAM, args.str("brief") + " " + error);
    daifilm::Film film;
    if (!daifilm::parse_film(film_text, &film, &error)) return Result::fail(code::BAD_PARAM, "the plan " + error);
    if (!write_text(out, film_text)) return Result::fail(code::IO, "cannot write " + out);
    Json done = Json::object();
    done.set("film", out).set("shots", (int)film.shots.size()).set("seconds", film.duration());
    return Result::success(done);
}

void register_film_plan() {
    add_command({ "film.plan",
                  "A film file from a short brief: genre (horror, action, product, dialogue, nature, mood) and "
                  "steps naming who, how long and in what mood.",
                  { { "project", STRING, false, "project folder" },
                    { "brief", STRING, true, "text file with the idea, relative to the project" },
                    { "out", STRING, true, "film file to write, relative to the project" } },
                  film_plan });
}

DAI_COMMAND_MODULE(register_film_plan)

}  // namespace
}  // namespace daiagent

// project.* - create and describe projects.
#include "../scene_file.hpp"
#include "../hitbox/model_hitbox.hpp"

#include "dai_project.h"

#include <cstdio>
#include <string>

namespace daiagent {
namespace {

Result project_create(const Args &args) {
    std::string path = args.str("path");
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    const size_t slash = path.find_last_of('/');
    const std::string parent = slash == std::string::npos ? "." : path.substr(0, slash);
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    char err[256] = { 0 };
    dai_project *project = dai_project_create(parent.c_str(), name.c_str(), err, sizeof(err));
    if (!project) return Result::fail(code::PROJECT, err);
    if (!daihitbox::mark_project(dai_project_path(project))) {
        dai_project_close(project);
        return Result::fail(code::IO, "cannot write the project's settings");
    }
    Json out = Json::object();
    out.set("project", dai_project_path(project)).set("scene", "scenes/main.daidalos");
    dai_project_close(project);
    return Result::success(out);
}

Result project_info(const Args &args) {
    SceneFile file;
    Result opened = file.open(args);
    if (!opened.ok) return opened;
    char err[256] = { 0 };
    dai_project *project = dai_project_open(file.ref().project.c_str(), err, sizeof(err));
    if (!project) return Result::fail(code::PROJECT, err);
    Json out = Json::object();
    dai_project_settings settings;
    dai_project_settings_load(project, &settings);
    out.set("name", dai_project_name(project)).set("path", file.ref().project)
       .set("title", settings.app_name).set("start_scene", settings.default_scene)
       .set("scene", file.ref().scene).set("nodes", file.nodes().size())
       .set("sim_running", session().running);
    dai_project_close(project);
    return Result::success(out);
}

Result set_start_scene(const Args &args, dai_project_settings *settings) {
    SceneFile start;            // refuses a scene that is missing or broken
    Result opened = start.open(args);
    if (!opened.ok) return opened;
    const std::string &scene = start.ref().scene;
    if (scene.size() >= sizeof(settings->default_scene))
        return Result::fail(code::BAD_PARAM, "the path of the scene is too long: " + scene);
    std::snprintf(settings->default_scene, sizeof(settings->default_scene), "%s", scene.c_str());
    return Result();
}

Result project_set(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    char err[256] = { 0 };
    dai_project *project = dai_project_open(ref.project.c_str(), err, sizeof(err));
    if (!project) return Result::fail(code::PROJECT, err);
    dai_project_settings settings;
    dai_project_settings_load(project, &settings);
    if (args.has("scene")) result = set_start_scene(args, &settings);
    const std::string title = args.str("title", settings.app_name);
    if (title.empty() || title.size() >= sizeof(settings.app_name))
        result = Result::fail(code::BAD_PARAM, "a title has 1 to " + std::to_string(sizeof(settings.app_name) - 1) + " bytes");
    std::snprintf(settings.app_name, sizeof(settings.app_name), "%s", title.c_str());
    if (result.ok && dai_project_settings_save(project, &settings) != DAI_OK)
        result = Result::fail(code::IO, "cannot write the project's settings");
    dai_project_close(project);
    if (!result.ok) return result;
    Json out = Json::object();
    out.set("title", settings.app_name).set("start_scene", settings.default_scene);
    return Result::success(out);
}

void register_project_commands() {
    add_command({ "project.create", "Creates a new, empty project directory.",
                  { { "path", STRING, true, "directory to create; its last part is the name" } },
                  project_create, true });
    add_command({ "project.set", "What the finished game is called and which scene it starts with.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
                    { "title", STRING, false, "name in the window's title and of the folder for saves" },
                    { "scene", STRING, false, "scene the game starts with, relative to the project" } },
                  project_set, true });
    add_command({ "project.info", "Name, title, start scene and size of a project.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
                    { "scene", STRING, false, "scene relative to the project" } },
                  project_info });
}

DAI_COMMAND_MODULE(register_project_commands)

}  // namespace
}  // namespace daiagent

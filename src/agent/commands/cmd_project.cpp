// project.* - create and describe projects.
#include "../scene_file.hpp"
#include "../hitbox/model_hitbox.hpp"

#include "dai_project.h"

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
    out.set("name", dai_project_name(project)).set("path", file.ref().project)
       .set("scene", file.ref().scene).set("nodes", file.nodes().size())
       .set("sim_running", session().running);
    dai_project_close(project);
    return Result::success(out);
}

void register_project_commands() {
    add_command({ "project.create", "Creates a new, empty project directory.",
                  { { "path", STRING, true, "directory to create; its last part is the name" } },
                  project_create, true });
    add_command({ "project.info", "Name, start scene and size of a project.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
                    { "scene", STRING, false, "scene relative to the project" } },
                  project_info });
}

DAI_COMMAND_MODULE(register_project_commands)

}  // namespace
}  // namespace daiagent

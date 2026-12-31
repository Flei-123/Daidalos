// export - the finished game as one file.
#include "../export/web_export.hpp"
#include "../scene_file.hpp"

#include "dai_doc.h"
#include "dai_project.h"
#include "dai_vfs.h"

#include <cstdio>
#include <sys/stat.h>

namespace daiagent {
namespace {

// What was built next to this program.
std::string beside_program(const char *name) {
    char self[1024] = { 0 };
    if (!dai_vfs_self_path(self, sizeof(self))) return name;
    const std::string path = self;
    return path.substr(0, path.find_last_of("/\\") + 1) + name;
}

// The runtime template (tools/build_runtime.sh).
std::string default_runtime() {
#ifdef _WIN32
    return beside_program("daidalos_runtime.exe");
#else
    return beside_program("daidalos_runtime");
#endif
}

// An empty start scene is a black window for the player, and nobody sees it before the game is out.
Result check_start_scene(const SceneRef &start) {
    dai_doc *doc = dai_doc_create();
    char err[256] = { 0 };
    const bool loaded = dai_doc_load(doc, start.path().c_str(), err, sizeof(err)) == DAI_OK;
    const bool empty = loaded && dai_doc_count(doc) == 0;
    dai_doc_destroy(doc);
    if (!loaded) return Result::fail(code::SCENE, "the game cannot start with " + start.path() + ": " + err);
    if (empty)
        return Result::fail(code::SCENE, "the game starts with " + start.scene +
                                         ", which is empty: name another one with project.set scene=");
    return Result();
}

Result export_game(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    char err[256] = { 0 };
    dai_project *project = dai_project_open(ref.project.c_str(), err, sizeof(err));
    if (!project) return Result::fail(code::PROJECT, err);
    const dai_boot_config boot = dai_project_boot_config(project);
    ref.scene = boot.scene;
    result = check_start_scene(ref);
    if (!result.ok) { dai_project_close(project); return result; }
    const std::string out_path = args.str("out");
    const std::string runtime = args.str("runtime", default_runtime());
    const std::string target = args.str("target", "native");
    if (target == "web") {
        Json out = Json::object();
        result = export_web(project, { out_path, args.str("player", beside_program("web/player")), runtime }, &out);
        dai_project_close(project);
        return result.ok ? Result::success(out) : result;
    }
    if (target != "native") {
        dai_project_close(project);
        return Result::fail(code::BAD_PARAM, "target is native or web");
    }
    const dai_result exported =
        dai_project_export(project, out_path.c_str(), runtime.c_str(), err, sizeof(err));
    dai_project_close(project);
    if (exported != DAI_OK) return Result::fail(code::IO, err);
#ifndef _WIN32
    chmod(out_path.c_str(), 0755);
#endif
    struct stat info {};
    stat(out_path.c_str(), &info);
    Json out = Json::object();
    out.set("game", out_path).set("bytes", (unsigned long long)info.st_size)
       .set("title", boot.title).set("start_scene", boot.scene);
    return Result::success(out);
}

void register_export_commands() {
    add_command({ "export", "Writes the game as one executable (runtime plus project archive), or as a web page (target=web).",
                  { { "project", STRING, false, "project directory" },
                    { "out", STRING, true, "file to write; with target=web a folder" },
                    { "target", STRING, false, "native (default) or web" },
                    { "player", STRING, false, "built web player (default: web/player next to this program)" },
                    { "runtime", STRING, false, "runtime template (default: next to this program)" } },
                  export_game, true });
}

DAI_COMMAND_MODULE(register_export_commands)

}  // namespace
}  // namespace daiagent

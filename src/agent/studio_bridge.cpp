#include "studio_bridge.hpp"

#include "dai_json.hpp"

#include <cstdlib>

#ifndef DAI_NO_AUDIO
#include "aulos_studio.h"
#endif

namespace daiagent {

std::string audio_project(const Args &args) {
    const char *env = std::getenv("DAI_PROJECT");
    std::string project = args.str("project", env ? env : "");
    while (project.size() > 1 && project.back() == '/') project.pop_back();
    return project;
}

std::string audio_path(const Args &args, const std::string &path) {
    const std::string project = audio_project(args);
    if (path.empty() || path[0] == '/' || project.empty()) return path;
    return project + "/" + path;
}

Json studio_params(const Args &args, const std::vector<const char *> &paths) {
    Json out = args.object() ? Json::from(args.object()) : Json::object();
    for (const char *name : paths)
        if (args.has(name)) out.set(name, audio_path(args, args.str(name)));
    return out;
}

Result run_studio(const std::string &command, const Json &params) {
#ifdef DAI_NO_AUDIO
    (void)command; (void)params;
    return Result::fail(code::IO, "built without audio (no libaulos.a): rebuild with AULOS=<checkout>");
#else
    char *reply = aul_studio_run(command.c_str(), params.dump().c_str());
    if (!reply) return Result::fail(code::IO, command + ": out of memory");
    const std::string text = reply;
    aul_studio_free(reply);
    daijson::Document document;
    std::string error;
    if (!document.parse(text.c_str(), text.size(), &error) || !document.root())
        return Result::fail(code::IO, command + ": unreadable reply: " + error);
    const daijson::Value *ok = document.root()->get("ok");
    if (!ok || !ok->boolean) return Result::fail(code::BAD_PARAM, document.root()->str_at("error", "failed"));
    return Result::success(Json::from(document.root()->get("data")));
#endif
}

}  // namespace daiagent

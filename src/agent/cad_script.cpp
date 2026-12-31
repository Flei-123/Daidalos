#include "cad_script.hpp"

#include "cad_report.hpp"
#include "text_file.hpp"

#include "dai_script.h"

#include <filesystem>

namespace daiagent {
namespace {

/* A CAD script has no scene: of the kit it gets the CAD part alone, the same
 * source behaviours see. */
const char *const KIT_CAD =
#include "kit/cad.inl"
    ;

struct Host {
    const std::string &folder;
    const std::map<std::string, double> &overrides;
    daijson::Json &parts;
    std::string answer;
};

/* A script names files inside the output folder, nowhere else. */
bool inside_folder(const std::string &folder, const std::string &name, std::string *path) {
    const std::filesystem::path wanted(name);
    if (name.empty() || wanted.is_absolute() || wanted.has_root_name()) return false;
    for (const std::filesystem::path &piece : wanted)
        if (piece == "..") return false;
    *path = (std::filesystem::path(folder) / wanted).string();
    return true;
}

/* The overrides this recipe has a parameter for, the script's own taking a back seat. */
bool overrides_for(const Host &host, const std::string &recipe, const std::string &own,
                   std::map<std::string, double> &out, std::string *error) {
    daijson::Document a, b;
    if (!a.parse(recipe.data(), recipe.size(), error) || !b.parse(own.data(), own.size(), error)) return false;
    if (!number_members(b.root(), out)) { *error = "parameter overrides must be numbers"; return false; }
    const daijson::Value *params = a.root() ? a.root()->get("params") : nullptr;
    for (const auto &o : host.overrides)
        if (params && params->get(o.first.c_str())) out[o.first] = o.second;
    return true;
}

bool build_and_save(Host &host, const std::string &recipe, const std::string &own, const std::string &files,
                    std::string *error) {
    std::map<std::string, double> set;
    daicad::Part part;
    daijson::Document list;
    if (!overrides_for(host, recipe, own, set, error) || !daicad::build_part(recipe, set, part, error) ||
        !list.parse(files.data(), files.size(), error))
        return false;
    std::vector<std::string> written;
    for (size_t i = 0; list.root() && i < list.root()->size(); ++i) {
        std::string path;
        if (!inside_folder(host.folder, list.root()->at(i)->string(), &path)) {
            *error = std::string("save() takes file names inside the output folder, not ") + list.root()->at(i)->string();
            return false;
        }
        if (!make_parent_dirs(path)) { *error = "cannot create the folder of " + path; return false; }
        if (!daicad::save_part(part, path, error)) return false;
        written.push_back(path);
    }
    daijson::Json report = part_report(part, written);
    host.answer = report.dump();
    host.parts.push(std::move(report));
    return true;
}

int build(const char *recipe, const char *own, const char *files, const char **answer, void *user) {
    Host &host = *static_cast<Host *>(user);
    std::string error;
    const bool good = build_and_save(host, recipe, own, files, &error);
    if (!good) host.answer = error;
    *answer = host.answer.c_str();
    return good ? 0 : 1;
}

}  // namespace

bool run_cad_script(const std::string &code, const std::string &name, const std::string &folder,
                    const std::map<std::string, double> &overrides, daijson::Json &parts, std::string *error) {
    char message[2048] = { 0 };
    dai_script *script = dai_script_create(message, sizeof(message));
    if (!script) { *error = message; return false; }
    Host host{ folder, overrides, parts, {} };
    const dai_script_cad_host kernel{ build, &host };
    dai_script_bind_cad(script, &kernel);
    const bool good = dai_script_eval(script, "globalThis.kit = {};", "kit", message, sizeof(message)) == DAI_OK &&
                      dai_script_eval(script, KIT_CAD, "kit/cad.inl", message, sizeof(message)) == DAI_OK &&
                      dai_script_eval(script, code.c_str(), name.c_str(), message, sizeof(message)) == DAI_OK;
    if (!good) *error = message;
    dai_script_destroy(script);
    return good;
}

}  // namespace daiagent

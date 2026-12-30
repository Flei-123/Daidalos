#include "model_hitbox.hpp"

#include "box_fit.hpp"

#include "../check/model_file.hpp"
#include "../text_file.hpp"

#include "../../game/hitbox_file.hpp"

#include <cstdio>

namespace daihitbox {
namespace {

const char *const PROJECT_MARK = "settings/hitboxes";

dai_vec3 point(const daimodel::V3 &v) { return { (float)v.x, (float)v.y, (float)v.z }; }

}  // namespace

bool write_hitbox(const std::string &glb, float tolerance, std::vector<dai_compound_part> *parts, std::string *error) {
    daicheck::ModelFile model;
    if (!daicheck::read_model(glb, &model)) {
        *error = "cannot read " + glb;
        return false;
    }
    std::vector<Triangle> triangles;
    for (const daicheck::ModelPart &p : model.parts)
        for (size_t i = 0; i + 2 < p.mesh.idx.size(); i += 3)
            triangles.push_back({ point(p.mesh.pos[p.mesh.idx[i]]), point(p.mesh.pos[p.mesh.idx[i + 1]]),
                                  point(p.mesh.pos[p.mesh.idx[i + 2]]) });
    parts->clear();
    if (model.joint_names.empty()) *parts = fit(triangles, tolerance);
    if (parts->empty()) {
        remove_hitbox(glb);
        return true;
    }
    if (daiagent::write_text(glb + daigame::HITBOX_SUFFIX, daigame::hitbox_text(*parts))) return true;
    *error = "cannot write " + glb + daigame::HITBOX_SUFFIX;
    return false;
}

void remove_hitbox(const std::string &glb) { std::remove((glb + daigame::HITBOX_SUFFIX).c_str()); }

bool project_wants_hitboxes(const std::string &glb) {
    std::error_code failed;
    std::filesystem::path folder = std::filesystem::absolute(glb, failed).parent_path();
    for (; folder.has_relative_path(); folder = folder.parent_path()) {
        // The first folder that is a project decides. A missing folder is no error here.
        std::error_code missing;
        if (std::filesystem::is_directory(folder / "settings", missing))
            return std::filesystem::exists(folder / PROJECT_MARK, missing);
    }
    return false;
}

bool mark_project(const std::string &project) {
    return daiagent::write_text(project + "/" + PROJECT_MARK,
                                "model.build fits a hitbox to every model of this project.\n");
}

}  // namespace daihitbox

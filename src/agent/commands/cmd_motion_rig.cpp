// model.rig - a skeleton and skin weights for a model that has none.
#include "../registry.hpp"

#include "../../motion/autorig/autorig.hpp"

namespace daiagent {
namespace {

using daimotion::autorig::Kind;

Result model_rig(const Args &args) {
    const std::string kind = args.str("kind", "auto");
    daimotion::autorig::Options options;
    if (kind == "biped") options.kind = Kind::BIPED;
    else if (kind == "quadruped") options.kind = Kind::QUADRUPED;
    else if (kind != "auto") return Result::fail(code::BAD_PARAM, "kind is auto, biped or quadruped");
    options.yaw_given = args.has("yaw");
    options.yaw_deg = args.num("yaw", 0);
    daimotion::autorig::Rigged report;
    std::string error;
    if (!daimotion::autorig::rig_glb(args.str("model"), args.str("out"), options, report, &error))
        return Result::fail(code::BAD_PARAM, error);
    Json joints = Json::object();
    for (const daimodel::Joint &j : report.skeleton.joints) {
        Json at = Json::array();
        at.push(j.pos.x).push(j.pos.y).push(j.pos.z);
        joints.set(j.name, at);
    }
    Json out = Json::object();
    out.set("out", args.str("out")).set("kind", report.kind == Kind::QUADRUPED ? "quadruped" : "biped")
       .set("yaw", report.yaw_deg).set("vertices", static_cast<int>(report.vertices)).set("joints", joints);
    return Result::success(out);
}

void register_motion_rig_commands() {
    add_command({ "model.rig",
                  "Gives a .glb without a skeleton one: a biped with arms held out, or a quadruped.",
                  { { "model", STRING, true, ".glb; an existing skin is replaced" },
                    { "out", STRING, true, ".glb to write (may be the model)" },
                    { "kind", STRING, false, "auto, biped or quadruped (default auto)" },
                    { "yaw", NUMBER, false, "degrees the figure looks from +Z towards +X (default: read from the shape)" } },
                  model_rig, true });
}

DAI_COMMAND_MODULE(register_motion_rig_commands)

}  // namespace
}  // namespace daiagent

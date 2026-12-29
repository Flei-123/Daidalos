#include "scene_file.hpp"
#include "text_file.hpp"

#include "dai_euler.h"
#include "dai_node_fields.h"

namespace daiagent {
namespace {

const char *shape_name(int shape) {
    switch (shape) {
    case DAI_SHAPE_BOX:      return "box";
    case DAI_SHAPE_SPHERE:   return "sphere";
    case DAI_SHAPE_CAPSULE:  return "capsule";
    case DAI_SHAPE_CYLINDER: return "cylinder";
    }
    return "compound";
}

const char *motion_name(int motion) {
    if (motion == DAI_DYNAMIC) return "dynamic";
    if (motion == DAI_KINEMATIC) return "kinematic";
    return "static";
}

const char *land_kind(const dai_node_desc &r) {
    return r.terrain ? "terrain" : r.water ? "water" : r.sky ? "sky" : r.air ? "air" : r.storm ? "storm" : "scatter";
}

// One component of a node, by the names scene.set takes in props.
Json component_props(const dai_node_desc &r, const std::string &component) {
    const std::string prefix = component + ".";
    Json out = Json::object();
    for (const dainode::Field &f : dainode::kFields) {
        if (std::strncmp(f.property, prefix.c_str(), prefix.size()) != 0) continue;
        switch (f.kind) {
        case dainode::Kind::INTEGER: out.set(f.property, *dainode::at<int>(r, f)); break;
        case dainode::Kind::NUMBER:  out.set(f.property, *dainode::at<float>(r, f)); break;
        case dainode::Kind::VECTOR:  out.set(f.property, Json::vec3(*dainode::at<dai_vec3>(r, f))); break;
        case dainode::Kind::TEXT:    out.set(f.property, dainode::at<char>(r, f)); break;
        }
    }
    if (r.terrain) out.set("terrain.layers", r.materials);
    return out;
}

void add_detail(Json &out, const dai_node_desc &r) {
    float degrees[3];
    dai_quat_to_euler(r.rotation, degrees);
    out.set("rot", Json::vec3(dai_vec3{ degrees[0], degrees[1], degrees[2] }));
    if (r.color.x || r.color.y || r.color.z) out.set("color", Json::vec3(r.color));
    if (r.light) {
        out.set("intensity", r.light_intensity).set("range", r.light_range);
        if (r.light_width > 0 || r.light_height > 0) out.set("width", r.light_width).set("height", r.light_height);
    }
    if (r.camera) out.set("fov", r.camera_fov);
    if (r.camera_shift != 0) out.set("shift", r.camera_shift);
    if (r.camera_near > 0) out.set("near", r.camera_near);
    if (r.camera_far > 0) out.set("far", r.camera_far);
    if (r.environment[0]) out.set("environment", r.environment);
    if (r.camera_effects[0]) out.set("effects", r.camera_effects);
    out.set("body", !r.no_body).set("visible", !r.hidden);
    if (r.disabled) out.set("disabled", true);
    if (r.materials[0] && !r.terrain) out.set("material", r.materials);
    if (r.asset[0]) out.set("asset", r.asset);
    if (r.text_on) out.set("text", r.text);
    if (dai_node_is_land(&r)) out.set("props", component_props(r, land_kind(r)));
    else if (r.glow) out.set("props", component_props(r, "glow"));
    else if (r.emitter) out.set("props", component_props(r, "emitter"));
    else if (r.screen) out.set("props", component_props(r, "screen"));
    else if (r.slime) out.set("props", component_props(r, "slime"));
    else if (r.decal) out.set("props", component_props(r, "decal"));
    if (r.light_flicker > 0) out.set("flicker", r.light_flicker);
}

}  // namespace

Json node_json(const dai_doc *doc, dai_node node, bool detail) {
    dai_node_desc r{};
    Json out = Json::object();
    if (dai_doc_get(doc, node, &r) != DAI_OK) return out;
    out.set("id", (unsigned)node).set("name", r.name);
    if (r.camera) out.set("kind", "camera");
    else if (r.emitter) out.set("kind", "emitter");
    else if (r.slime) out.set("kind", "slime");
    else if (r.decal) out.set("kind", "decal");
    else if (r.light) out.set("kind", "light");
    else if (r.light_off) out.set("kind", "light").set("on", false);
    else if (r.reflection_box.x > 0) out.set("kind", "reflection").set("size", Json::vec3(r.reflection_box));
    else if (dai_node_is_land(&r)) out.set("kind", land_kind(r));
    else if (!r.hidden) out.set("kind", shape_name(r.shape));
    else out.set("kind", "empty");
    out.set("pos", Json::vec3(r.position));
    if (r.emitter) out.set("size", Json::vec3(r.emitter_box));
    else if (r.slime) out.set("size", Json::vec3(r.slime_size));
    else if (r.decal) out.set("size", Json::vec3(r.decal_size));
    else if (!r.camera && !r.light && !r.hidden && !dai_node_is_land(&r))
        out.set("size", Json::vec3(dai_vec3{ r.half_extent.x * 2, r.half_extent.y * 2,
                                             r.half_extent.z * 2 }));
    if (!r.no_body && r.motion != DAI_STATIC) out.set("motion", motion_name(r.motion));
    if (r.tag[0]) out.set("tag", r.tag);
    if (r.script[0]) out.set("script", r.script);
    if (r.parent) out.set("parent", (unsigned)r.parent);
    if (detail) add_detail(out, r);
    return out;
}

Result SceneFile::open(const Args &args) {
    Result resolved = resolve_scene(args, &ref_);
    if (!resolved.ok) return resolved;
    doc_ = dai_doc_create();
    char err[256] = { 0 };
    if (dai_doc_load(doc_, ref_.path().c_str(), err, sizeof(err)) != DAI_OK)
        return Result::fail(code::SCENE, "cannot load " + ref_.path() + ": " + err);
    return Result();
}

Result SceneFile::create(const Args &args) {
    Result resolved = resolve_scene(args, &ref_);
    if (!resolved.ok) return resolved;
    if (FILE *there = std::fopen(ref_.path().c_str(), "rb")) {
        std::fclose(there);
        return Result::fail(code::BAD_PARAM, ref_.path() + " is there already");
    }
    if (!make_parent_dirs(ref_.path())) return Result::fail(code::IO, "cannot make the folder of " + ref_.path());
    doc_ = dai_doc_create();
    return save();
}

Result SceneFile::save() {
    if (dai_doc_save(doc_, ref_.path().c_str()) != DAI_OK)
        return Result::fail(code::IO, "cannot write " + ref_.path());
    stop_session();
    return Result();
}

std::vector<dai_node> SceneFile::nodes() const {
    std::vector<dai_node> out(dai_doc_count(doc_));
    if (!out.empty()) dai_doc_nodes(doc_, out.data(), (uint32_t)out.size());
    return out;
}

Result SceneFile::find(const daijson::Value *key, dai_node *out) const {
    if (key && key->type == daijson::Value::NUMBER) {
        *out = (dai_node)key->number;
        if (dai_doc_valid(doc_, *out)) return Result();
        return Result::fail(code::NOT_FOUND, "no node with id " + Json(key->number).dump());
    }
    const std::string name = key ? key->string() : "";
    int found = 0;
    for (dai_node n : nodes()) {
        dai_node_desc r{};
        if (dai_doc_get(doc_, n, &r) == DAI_OK && name == r.name) { *out = n; ++found; }
    }
    if (found == 1) return Result();
    if (!found) return Result::fail(code::NOT_FOUND, "no node named '" + name + "'");
    return Result::fail(code::BAD_PARAM, "several nodes are named '" + name + "', use the id");
}

}  // namespace daiagent

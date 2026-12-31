// scene.* - read and edit a scene file.
#include "../scene_file.hpp"

#include "dai_emitter_presets.h"
#include "dai_euler.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace daiagent {
namespace {

struct Kind { const char *name; int shape; bool visible; };
const Kind KINDS[] = {
    { "box", DAI_SHAPE_BOX, true },           { "sphere", DAI_SHAPE_SPHERE, true },
    { "capsule", DAI_SHAPE_CAPSULE, true },   { "cylinder", DAI_SHAPE_CYLINDER, true },
    { "camera", DAI_SHAPE_BOX, false },       { "light", DAI_SHAPE_BOX, false },
    { "empty", DAI_SHAPE_BOX, false },        { "reflection", DAI_SHAPE_BOX, false },
    { "terrain", DAI_SHAPE_BOX, true },       { "water", DAI_SHAPE_BOX, true },
    { "scatter", DAI_SHAPE_BOX, true },       { "sky", DAI_SHAPE_BOX, true },
    { "air", DAI_SHAPE_BOX, true },          { "fire", DAI_SHAPE_BOX, false },
    { "smoke", DAI_SHAPE_BOX, false },        { "sparks", DAI_SHAPE_BOX, false },
    { "snow", DAI_SHAPE_BOX, false },         { "dust", DAI_SHAPE_BOX, false },
    { "jet", DAI_SHAPE_BOX, false },
    { "lights", DAI_SHAPE_BOX, false },       { "dirt", DAI_SHAPE_BOX, false },
    { "swarm", DAI_SHAPE_BOX, true },         { "storm", DAI_SHAPE_BOX, true },
    { "swarm", DAI_SHAPE_BOX, true },         { "slime", DAI_SHAPE_BOX, false },
    { "decal", DAI_SHAPE_BOX, false },
};

const Kind *find_kind(const std::string &name) {
    for (const Kind &k : KINDS)
        if (name == k.name) return &k;
    return nullptr;
}

// Cameras and lights look down their local -Z.
dai_quat look_rotation(const dai_vec3 &from, const dai_vec3 &to) {
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float yaw = std::atan2(-x, -z);
    const float pitch = std::atan2(y, std::sqrt(x * x + z * z));
    const float sy = std::sin(yaw * 0.5f), cy = std::cos(yaw * 0.5f);
    const float sp = std::sin(pitch * 0.5f), cp = std::cos(pitch * 0.5f);
    return dai_quat{ cy * sp, sy * cp, -sy * sp, cy * cp };   // yaw * pitch
}

bool parse_motion(const std::string &name, int *out) {
    if (name == "static") *out = DAI_STATIC;
    else if (name == "dynamic") *out = DAI_DYNAMIC;
    else if (name == "kinematic") *out = DAI_KINEMATIC;
    else return false;
    return true;
}

const int LIGHT_AREA = 4;       // dai_node_desc::light

bool parse_light(const std::string &name, int *out) {
    if (name == "point") *out = 1;
    else if (name == "spot") *out = 2;
    else if (name == "sun") *out = 3;
    else if (name == "area") *out = LIGHT_AREA;
    else return false;
    return true;
}

// What `size` means depends on what the node is.
void set_size(const dai_vec3 &v, dai_node_desc *r) {
    if (r->terrain) r->terrain_size = v.x;
    else if (r->water) r->water_size = v;
    else if (r->scatter) r->scatter_size = v;
    else if (r->emitter) r->emitter_box = v;
    else if (r->dirt) r->dirt_size = v;
    else if (r->swarm) r->swarm_area = v;
    else if (r->slime) r->slime_size = v;
    else if (r->decal) r->decal_size = v;
    else if (r->reflection_box.x > 0) r->reflection_box = v;
    else if (r->light == LIGHT_AREA) { r->light_width = v.x; r->light_height = v.y; }
    else r->half_extent = dai_vec3{ v.x * 0.5f, v.y * 0.5f, v.z * 0.5f };
}

// The fields scene.add and scene.set share.
Result apply_fields(const Args &args, const SceneFile &file, dai_node_desc *r) {
    dai_vec3 v{};
    if (args.has("name")) std::snprintf(r->name, sizeof(r->name), "%s", args.str("name").c_str());
    if (args.has("tag")) std::snprintf(r->tag, sizeof(r->tag), "%s", args.str("tag").c_str());
    if (args.has("script")) std::snprintf(r->script, sizeof(r->script), "%s", args.str("script").c_str());
    if (args.vec3("position", &v)) r->position = v;
    else if (args.has("position")) return Result::fail(code::BAD_PARAM, "position is [x,y,z]");
    if (args.vec3("size", &v)) set_size(v, r);
    else if (args.has("size")) return Result::fail(code::BAD_PARAM, "size is [x,y,z]");
    if (args.vec3("color", &v)) r->color = v;
    if (args.vec3("rotation", &v)) {
        const float degrees[3] = { v.x, v.y, v.z };
        r->rotation = dai_euler_to_quat(degrees);
    }
    if (args.vec3("look_at", &v)) r->rotation = look_rotation(r->position, v);
    if (args.has("motion")) {
        if (!parse_motion(args.str("motion"), &r->motion))
            return Result::fail(code::BAD_PARAM, "motion is static, dynamic or kinematic");
        r->no_body = 0;
    }
    if (args.has("parent")) {
        dai_node parent = DAI_INVALID_NODE;
        Result found = file.find(args.raw("parent"), &parent);
        if (!found.ok) return found;
        r->parent = parent;
    }
    return Result();
}

Result apply_props(const Args &args, SceneFile &file, dai_node node) {
    const daijson::Value *props = args.raw("props");
    if (!props) return Result();
    for (const daijson::Member &m : props->members) {
        Result set = set_property(file.doc(), node, m.key, m.value);
        if (!set.ok) return set;
    }
    return Result();
}

bool has_main_camera(const SceneFile &file) {
    for (dai_node n : file.nodes()) {
        dai_node_desc r{};
        if (dai_doc_get(file.doc(), n, &r) == DAI_OK && !std::strcmp(r.tag, "MainCamera")) return true;
    }
    return false;
}

Result describe_kind(const Args &args, const SceneFile &file, dai_node_desc *r) {
    const std::string name = args.str("kind", "box");
    const Kind *kind = find_kind(name);
    if (!kind) return Result::fail(code::BAD_PARAM, "unknown kind '" + name + "'");
    r->shape = kind->shape;
    r->hidden = !kind->visible;
    r->no_body = !kind->visible;
    if (name == "camera") {
        r->camera = 1;
        r->camera_fov = 60.0f;
        if (!has_main_camera(file)) std::snprintf(r->tag, sizeof(r->tag), "MainCamera");
    }
    r->terrain = name == "terrain";
    r->water = name == "water";
    r->scatter = name == "scatter";
    r->sky = name == "sky";
    r->air = name == "air";
    r->storm = name == "storm";
    r->lights = name == "lights";
    r->dirt = name == "dirt";
    r->swarm = name == "swarm";
    r->slime = name == "slime";
    r->decal = name == "decal";
    if (r->lights || r->dirt || r->swarm || r->slime || r->decal) r->no_body = 1;
    if (dai_node_is_land(r)) r->no_body = 1;
    if (const dai_emitter_preset *preset = dai_emitter_preset_named(name.c_str())) {
        dai_vec3 size = preset->box;
        args.vec3("size", &size);
        dai_emitter_preset_apply(*preset, size, r);
    }
    if (name == "reflection") r->reflection_box = dai_vec3{ 1, 1, 1 };
    if (name == "light") {
        if (!parse_light(args.str("light", "point"), &r->light))
            return Result::fail(code::BAD_PARAM, "light is point, spot, area or sun");
        r->light_intensity = (float)args.num("intensity", 1.0);
        r->light_range = (float)args.num("range", 10.0);
    }
    return Result();
}

Result scene_create(const Args &args) {
    SceneFile file;
    Result result = file.create(args);
    return result.ok ? Result::success(Json::object().set("scene", file.ref().scene)) : result;
}

Result add_node(const Args &args, SceneFile &file, dai_node *node) {
    dai_node_desc r = dai_node_desc_default();
    Result result = describe_kind(args, file, &r);
    if (!result.ok) return result;
    result = apply_fields(args, file, &r);
    if (!result.ok) return result;
    *node = dai_doc_add(file.doc(), &r);
    if (!*node) return Result::fail(code::SCENE, "the document refused the node");
    return apply_props(args, file, *node);
}

Result scene_add(const Args &args) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    dai_node node = DAI_INVALID_NODE;
    result = add_node(args, file, &node);
    if (!result.ok) return result;
    result = file.save();
    if (!result.ok) return result;
    Json out = Json::object();
    out.set("id", (unsigned)node);
    return Result::success(out);
}

// Opening and saving the scene is what costs time, so a list does both once. All of it or nothing.
Result scene_add_many(const Args &args) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    Json ids = Json::array();
    const daijson::Value *nodes = args.raw("nodes");
    for (size_t i = 0; i < nodes->size(); ++i) {
        const Args entry(nodes->at(i));
        dai_node node = DAI_INVALID_NODE;
        result = validate(*find_command("scene.add"), entry.object());
        if (result.ok) result = add_node(entry, file, &node);
        if (!result.ok) {
            result.message = "nodes[" + std::to_string(i) + "] " + entry.str("name") + ": " + result.message;
            return result;
        }
        ids.push((unsigned)node);
    }
    result = file.save();
    if (!result.ok) return result;
    Json out = Json::object();
    out.set("ids", ids);
    return Result::success(out);
}

Result scene_set(const Args &args) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    dai_node node = DAI_INVALID_NODE;
    result = file.find(args.raw("node"), &node);
    if (!result.ok) return result;
    dai_node_desc r{};
    dai_doc_get(file.doc(), node, &r);
    result = apply_fields(args, file, &r);
    if (!result.ok) return result;
    dai_doc_set(file.doc(), node, &r);
    result = apply_props(args, file, node);
    if (!result.ok) return result;
    result = file.save();
    if (!result.ok) return result;
    return Result::success(node_json(file.doc(), node, false));
}

Result scene_remove(const Args &args) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    dai_node node = DAI_INVALID_NODE;
    result = file.find(args.raw("node"), &node);
    if (!result.ok) return result;
    dai_doc_remove(file.doc(), node);
    result = file.save();
    if (!result.ok) return result;
    Json out = Json::object();
    out.set("nodes", file.nodes().size());
    return Result::success(out);
}

Result scene_inspect(const Args &args) {
    SceneFile file;
    Result result = file.open(args);
    if (!result.ok) return result;
    const std::string filter = args.str("name");
    const bool detail = args.flag("detail", false);
    Json list = Json::array();
    for (dai_node n : file.nodes()) {
        dai_node_desc r{};
        if (dai_doc_get(file.doc(), n, &r) != DAI_OK) continue;
        if (!filter.empty() && !std::strstr(r.name, filter.c_str())) continue;
        list.push(node_json(file.doc(), n, detail));
    }
    Json out = Json::object();
    out.set("scene", file.ref().scene).set("nodes", list);
    return Result::success(out);
}

std::vector<Param> target_params() {
    return { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
             { "scene", STRING, false, "scene relative to the project" } };
}

std::vector<Param> field_params() {
    return { { "position", ARRAY, false, "[x,y,z] metres, Y is up" },
             { "size", ARRAY, false, "[x,y,z] full extents; sphere/capsule/cylinder: x = diameter; reflection: the room; "
                                     "light=area: [width,height,0]; terrain, water, scatter: the ground covered; "
                                     "fire, smoke, sparks, snow, dust, jet: the box they start in" },
             { "rotation", ARRAY, false, "[x,y,z] degrees" },
             { "look_at", ARRAY, false, "[x,y,z] point a camera, spot or area lamp faces; for light=sun: where the sun stands" },
             { "motion", STRING, false, "static, dynamic or kinematic" },
             { "color", ARRAY, false, "[r,g,b] 0..1" },
             { "tag", STRING, false, "free text tag; the camera is MainCamera" },
             { "script", STRING, false, "behaviour(s) under assets/, e.g. player.js{speed=4};b.js" },
             { "parent", ANY, false, "parent node, name or id" },
             { "props", OBJECT, false, "{component.path: value}, e.g. rigidbody.friction" } };
}

std::vector<Param> join(std::vector<Param> a, const std::vector<Param> &b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

void register_scene_commands() {
    add_command({ "scene.inspect", "Lists the nodes of a scene (short form).",
                  join(target_params(), { { "name", STRING, false, "only names containing this" },
                                          { "detail", BOOLEAN, false, "all fields" } }),
                  scene_inspect });
    add_command({ "scene.add", "Adds a node and saves the scene. Returns its id.",
                  join(join(target_params(), {
                           { "name", STRING, true, "node name" },
                           { "kind", STRING, false,
                             "box (default), sphere, capsule, cylinder, camera, light, reflection (docs/LIGHTING.md), "
                             "terrain, water, scatter, sky, air (docs/LAND.md: say the rest in props), storm (docs/SEA.md), "
                             "fire, smoke, sparks, snow, dust, jet (docs/EFFECTS.md), empty" },
                           { "light", STRING, false, "kind=light: point (default), spot, area (a rectangle), sun" },
                           { "intensity", NUMBER, false, "kind=light: brightness" },
                           { "range", NUMBER, false, "kind=light: reach in metres" } }),
                       field_params()),
                  scene_add, true });
    add_command({ "scene.add_many", "Adds a list of nodes and saves the scene once: for more than a handful. All of them or none.",
                  join(target_params(), { { "nodes", ARRAY, true, "objects with the fields of scene.add; a parent comes before its children" } }),
                  scene_add_many, true });
    add_command({ "scene.set", "Changes a node and saves the scene.",
                  join(join(target_params(), {
                           { "node", ANY, true, "node name or id" },
                           { "name", STRING, false, "new name" } }),
                       field_params()),
                  scene_set, true });
    add_command({ "scene.create", "Adds an empty scene to a project.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
                    { "scene", STRING, true, "file to write, relative to the project: scenes/<name>.daidalos" } },
                  scene_create, true });
    add_command({ "scene.remove", "Removes a node (and its children) and saves the scene.",
                  join(target_params(), { { "node", ANY, true, "node name or id" } }),
                  scene_remove, true });
}

DAI_COMMAND_MODULE(register_scene_commands)

}  // namespace
}  // namespace daiagent

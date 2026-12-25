// scene.set property paths go through the very table behaviours use
// (include/dai_props_host.inl), so both spell and convert them the same way.
#include "scene_file.hpp"

#include "dai_effects.h"
#include "dai_environment.h"
#include "land/sky_stops.hpp"

namespace {
dai_doc *g_prop_doc = nullptr;   // what the table below reads and writes
}

#define DAI_PROPS_DOC g_prop_doc
#include "dai_props_host.inl"

namespace daiagent {
namespace {

Result wrong_type(const std::string &path, const char *expected) {
    return Result::fail(code::BAD_PARAM, "'" + path + "' takes " + expected);
}

bool is_sky_colors(const std::string &path) { return path == "sky.sunward" || path == "sky.away"; }

// The scene file refuses to load with a text the renderer does not understand.
Result check_text(const std::string &path, const std::string &text) {
    char error[256] = { 0 };
    int understood = text.find('\n') == std::string::npos;
    if (understood && path == "camera.effects") {
        dai_effects effects{};
        understood = dai_effects_parse(text.c_str(), &effects, nullptr, error, sizeof(error));
    } else if (understood && is_sky_colors(path)) {
        dai_sky_stop stops[DAI_SKY_STOPS];
        uint32_t count = 0;
        std::string why;
        understood = text.size() < sizeof(dai_node_desc::sky_sunward) &&
                     dailand::read_sky_stops(text.c_str(), stops, &count, &why);
        std::snprintf(error, sizeof(error), "%s", why.c_str());
    } else if (understood && path == "environment") {
        dai_environment env{};
        understood = text.size() < sizeof(dai_node_desc::environment) &&
                     dai_environment_parse(text.c_str(), &env, error, sizeof(error));
    }
    if (understood) return Result();
    return Result::fail(code::BAD_PARAM, error[0] ? error : path + " is a single, shorter line");
}

// The scene file refuses to load with a surface nobody knows.
Result check_surface(const std::string &name) {
    dai_surface known{};
    if (name.empty() || dai_surface_preset(name.c_str(), &known)) return Result();
    std::string names;
    for (uint32_t i = 0; i < dai_surface_count(); ++i) names += std::string(i ? ", " : "") + dai_surface_name(i);
    return Result::fail(code::BAD_PARAM, "unknown surface '" + name + "' (" + names + ")");
}

Result set_vector(dai_node node, const std::string &path, const daijson::Value *value) {
    if (value->type != daijson::Value::ARRAY || value->size() != 3) return wrong_type(path, "[x,y,z]");
    const double xyz[3] = { value->at(0)->num(), value->at(1)->num(), value->at(2)->num() };
    comp_set_vec(node, path.c_str(), xyz);
    return Result();
}

}  // namespace

Result set_property(dai_doc *doc, dai_node node, const std::string &path,
                    const daijson::Value *value) {
    g_prop_doc = doc;
    dai_node_desc record{};
    if (dai_doc_get(doc, node, &record) != DAI_OK)
        return Result::fail(code::NOT_FOUND, "no such node");
    if (comp_transform_vec(path.c_str())) return set_vector(node, path, value);
    if (path == "material") {
        comp_set_str(node, path.c_str(), value->string());
        return Result();
    }
    const PropRef ref = prop_ref(record, path.c_str());
    switch (ref.kind) {
    case P_VEC: return set_vector(node, path, value);
    case P_STR:
        if (value->type != daijson::Value::STRING) return wrong_type(path, "a string");
        if (path == "camera.effects" || path == "environment" || is_sky_colors(path) || path == "rigidbody.surface") {
            Result understood = path == "rigidbody.surface" ? check_surface(value->string())
                                                            : check_text(path, value->string());
            if (!understood.ok) return understood;
        }
        comp_set_str(node, path.c_str(), value->string());
        return Result();
    case P_NUM:
        if (value->type != daijson::Value::NUMBER && value->type != daijson::Value::BOOL)
            return wrong_type(path, "a number");
        comp_set_num(node, path.c_str(), value->type == daijson::Value::BOOL
                                             ? (value->boolean ? 1.0 : 0.0) : value->number);
        return Result();
    case P_NONE: break;
    }
    return Result::fail(code::BAD_PARAM, "unknown property '" + path +
                        "' (names as in node.setNum/setVec, docs/SCRIPTING.md)");
}

}  // namespace daiagent

#include "registry.hpp"

#include <algorithm>
#include <cstring>

namespace daiagent {
namespace {

std::vector<Command> &table() {
    static std::vector<Command> commands;   // built during static initialisation
    return commands;
}

const char *type_name(ParamType t) {
    switch (t) {
    case STRING:  return "string";
    case NUMBER:  return "number";
    case INTEGER: return "integer";
    case BOOLEAN: return "boolean";
    case ARRAY:   return "array";
    case OBJECT:  return "object";
    case ANY:     return "any";
    }
    return "any";
}

bool matches(ParamType t, const daijson::Value *v) {
    switch (t) {
    case STRING:  return v->type == daijson::Value::STRING || v->type == daijson::Value::NUMBER;
    case NUMBER:  return v->type == daijson::Value::NUMBER;
    case INTEGER: return v->type == daijson::Value::NUMBER && v->number == (double)(long long)v->number;
    case BOOLEAN: return v->type == daijson::Value::BOOL;
    case ARRAY:   return v->type == daijson::Value::ARRAY;
    case OBJECT:  return v->type == daijson::Value::OBJECT;
    case ANY:     return true;
    }
    return false;
}

const Param *find_param(const Command &c, const std::string &name) {
    for (const Param &p : c.params)
        if (name == p.name) return &p;
    return nullptr;
}

}  // namespace

void add_command(const Command &command) {
    std::vector<Command> &all = table();
    auto at = std::lower_bound(all.begin(), all.end(), command,
        [](const Command &a, const Command &b) { return std::strcmp(a.name, b.name) < 0; });
    all.insert(at, command);
}

const std::vector<Command> &commands() { return table(); }

const Command *find_command(const std::string &name) {
    for (const Command &c : table())
        if (name == c.name) return &c;
    return nullptr;
}

std::string Args::str(const char *name, const std::string &fallback) const {
    const daijson::Value *v = raw(name);
    if (v && v->type == daijson::Value::STRING) return v->str;
    if (v && v->type == daijson::Value::NUMBER) return Json(v->number).dump();
    return fallback;
}

double Args::num(const char *name, double fallback) const {
    const daijson::Value *v = raw(name);
    return v ? v->num(fallback) : fallback;
}

int Args::integer(const char *name, int fallback) const {
    return (int)num(name, fallback);
}

bool Args::flag(const char *name, bool fallback) const {
    const daijson::Value *v = raw(name);
    return v && v->type == daijson::Value::BOOL ? v->boolean : fallback;
}

bool Args::vec3(const char *name, dai_vec3 *out) const {
    const daijson::Value *v = raw(name);
    if (!v || v->size() != 3) return false;
    *out = dai_vec3{ (float)v->at(0)->num(), (float)v->at(1)->num(), (float)v->at(2)->num() };
    return true;
}

Result validate(const Command &command, const daijson::Value *args) {
    if (args) {
        for (const daijson::Member &m : args->members) {
            const Param *p = find_param(command, m.key);
            if (!p)
                return Result::fail(code::BAD_PARAM, std::string(command.name) +
                                    " has no parameter '" + m.key + "'");
            if (m.value->type != daijson::Value::NUL && !matches(p->type, m.value))
                return Result::fail(code::BAD_PARAM, "'" + m.key + "' must be " + type_name(p->type));
        }
    }
    for (const Param &p : command.params) {
        if (p.required && !(args && args->get(p.name)))
            return Result::fail(code::BAD_PARAM, std::string(command.name) + " needs '" + p.name + "'");
    }
    return Result();
}

Result dispatch(const std::string &name, const daijson::Value *args) {
    const Command *command = find_command(name);
    if (!command)
        return Result::fail(code::UNKNOWN_COMMAND, "unknown command '" + name + "' (see 'api')");
    Result checked = validate(*command, args);
    if (!checked.ok) return checked;
    return command->run(Args(args));
}

Json api_json() {
    Json list = Json::array();
    for (const Command &c : table()) {
        Json params = Json::array();
        for (const Param &p : c.params) {
            Json param = Json::object();
            param.set("name", p.name).set("type", type_name(p.type));
            if (p.required) param.set("required", true);
            param.set("help", p.help);
            params.push(param);
        }
        Json command = Json::object();
        command.set("name", c.name).set("summary", c.summary).set("params", params);
        command.set("writes", c.writes);
        list.push(command);
    }
    return list;
}

}  // namespace daiagent

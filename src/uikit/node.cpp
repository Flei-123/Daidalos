#include "dai_uikit.h"

namespace daiui {

const Value *Node::get(const char *name) const {
    for (const auto &prop : props)
        if (prop.first == name) return &prop.second;
    return nullptr;
}

double Node::number(const char *name, double fallback) const {
    const Value *v = get(name);
    return v && v->type == Value::NUMBER ? v->number : fallback;
}

bool Node::flag(const char *name, bool fallback) const {
    const Value *v = get(name);
    if (!v) return fallback;
    if (v->type == Value::BOOL) return v->boolean;
    return v->type == Value::NUMBER ? v->number != 0 : fallback;
}

std::string Node::string(const char *name, const std::string &fallback) const {
    const Value *v = get(name);
    return v && v->type == Value::STRING ? v->text : fallback;
}

Node &Node::set(const std::string &name, Value value) {
    for (auto &prop : props)
        if (prop.first == name) { prop.second = std::move(value); return *this; }
    props.emplace_back(name, std::move(value));
    return *this;
}

}  // namespace daiui

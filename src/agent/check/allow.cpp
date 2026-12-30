#include "allow.hpp"

#include "../text_file.hpp"

#include "dai_json.hpp"

#include <algorithm>

namespace daicheck {
namespace {

struct Exception {
    std::string node, kind;
};

// "Lamp*" stands for every node whose name starts with Lamp.
bool named(const std::string &pattern, const std::string &name) {
    if (!pattern.empty() && pattern.back() == '*') return name.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0;
    return pattern == name;
}

}  // namespace

bool apply_exceptions(const std::string &project, std::vector<Finding> *findings, int *allowed, std::string *error) {
    *allowed = 0;
    std::string text;
    if (!daiagent::read_text(project + "/settings/check_allow.json", &text)) return true;
    daijson::Document doc;
    if (!doc.parse(text.data(), text.size(), error) || !doc.root()) return false;
    std::vector<Exception> list;
    for (const daijson::Value *v : doc.root()->items) {
        const std::string node = v->str_at("node", ""), reason = v->str_at("reason", "");
        if (node.empty() || reason.empty()) {
            *error = "every entry of check_allow.json needs a \"node\" and a \"reason\"";
            return false;
        }
        list.push_back({ node, v->str_at("kind", "") });
    }
    const size_t before = findings->size();
    findings->erase(std::remove_if(findings->begin(), findings->end(), [&](const Finding &f) {
        return std::any_of(list.begin(), list.end(), [&](const Exception &e) {
            return (e.kind.empty() || e.kind == f.kind) && (named(e.node, f.node) || named(e.node, f.other));
        });
    }), findings->end());
    *allowed = (int)(before - findings->size());
    return true;
}

}  // namespace daicheck

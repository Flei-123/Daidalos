// Inspector values ("walkSpeed=2.2") turned into typed JavaScript, using the
// types the behaviour itself declares.
#include "script_params.hpp"

#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace daigame {
namespace {

// "let name = <literal>" - the declaration IS the field. Its type, "" for anything else:
// a function or a `var` of the same name belongs to the script alone.
std::string declared_type(const std::string &src, const std::string &name) {
    const std::string want = "let " + name;
    size_t v = std::string::npos;
    for (size_t at = src.find(want); at != std::string::npos; at = src.find(want, at + 1)) {
        const size_t sign = src.find_first_not_of(" \t", at + want.size());
        if (sign == std::string::npos || src[sign] != '=') continue;    // `let speedUp` is not `speed`
        v = src.find_first_not_of(" \t", sign + 1);
        break;
    }
    if (v == std::string::npos) return std::string();
    if (src[v] == '"' || src[v] == '\'') return "string";
    if (!src.compare(v, 4, "true") || !src.compare(v, 5, "false")) return "bool";
    if ((src[v] >= '0' && src[v] <= '9') || src[v] == '-' || src[v] == '.') return "float";
    return std::string();
}

// ---- an inspector value, with the TYPE the script declared ----------------
//
// The document stores a behaviour's fields as text: "walkSpeed=2.2,autoWalk=true".
// The editor turns each one back into a number, a boolean or a string using the
// type the script declared, and hands the script `params.walkSpeed = 2.2`.
// The runtime used to hand it `params.walkSpeed = "2.2"` - EVERY field a
// string - so a behaviour that checks `typeof v === "number"` fell back to its
// default in the shipped game and worked in the editor. That is the worst kind
// of bug: the game is not broken, it is subtly different.
//
// The types come out of the script itself, which is the only place they exist:
//   // @param float speed = 6      an explicit declaration
//   let sprinting = false;         a literal declaration (docs/SCRIPTING.md)
// and anything the file does not declare falls back to what the text looks
// like, because a value nobody declared still has to arrive as something.
std::string script_param_type(const char *code, size_t len,
                                     const std::string &name) {
    if (!code || !len || name.empty()) return std::string();
    std::string src(code, len);
    size_t pos = 0;
    while ((pos = src.find("@param", pos)) != std::string::npos) {
        size_t eol = src.find('\n', pos);
        std::string line = src.substr(pos + 6, eol == std::string::npos ? eol : eol - pos - 6);
        std::vector<std::string> tok;
        size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            size_t st = i;
            while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '=') ++i;
            if (i > st) tok.push_back(line.substr(st, i - st));
            if (i < line.size() && line[i] == '=') break;
        }
        pos = (eol == std::string::npos) ? src.size() : eol;
        if (tok.size() >= 2 && tok[1] == name) return tok[0];
        if (tok.size() == 1 && tok[0] == name) return std::string();
    }
    return declared_type(src, name);
}

// The value, spelled as JavaScript. A string is quoted (and its quotes and
// backslashes escaped, or a Windows path in a text field would end the literal
// and the whole params object with it).
std::string script_param_js(const std::string &val, const std::string &type) {
    auto quoted = [&]() {
        std::string out = "\"";
        for (char c : val) {
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
        out += '"';
        return out;
    };
    auto looks_number = [&]() {
        if (val.empty()) return false;
        char *end = nullptr;
        std::strtod(val.c_str(), &end);
        return end && *end == 0;
    };
    if (type == "float" || type == "int")
        return looks_number() ? val : std::string("0");
    if (type == "bool")
        return (val == "true" || val == "1") ? "true" : "false";
    if (type == "string" || type == "node" || type == "camera" || type == "light" ||
        type == "rigidbody" || type == "collider" || type == "sprite" ||
        type == "audio" || type == "mesh" || type == "transform" || type == "object")
        return quoted();
    // Undeclared: what it looks like. A node reference is a name, so it stays
    // a string - which is what scene.find() wants anyway.
    if (val == "true" || val == "false") return val;
    if (looks_number()) return val;
    return quoted();
}

// "a=1,b=x" as pairs.
std::vector<std::pair<std::string, std::string>> fields_of(const std::string &inner) {
    std::vector<std::pair<std::string, std::string>> out;
    for (size_t pos = 0; pos < inner.size();) {
        size_t comma = inner.find(',', pos);
        if (comma == std::string::npos) comma = inner.size();
        const std::string field = inner.substr(pos, comma - pos);
        const size_t eq = field.find('=');
        if (eq != std::string::npos && eq > 0) out.emplace_back(field.substr(0, eq), field.substr(eq + 1));
        pos = comma + 1;
    }
    return out;
}

}  // namespace

std::string script_params_js(const char *code, size_t len, const std::string &inner) {
    if (inner.empty()) return std::string();
    std::string js = "var params = {";
    for (const auto &[key, value] : fields_of(inner))
        js += "\"" + key + "\":" + script_param_js(value, script_param_type(code, len, key)) + ",";
    return js + "};";
}

std::string script_fields_js(const char *code, size_t len, const std::string &inner) {
    const std::string src(code ? code : "", code ? len : 0);
    std::string js;
    for (const auto &field : fields_of(inner))
        if (!declared_type(src, field.first).empty()) js += field.first + "=params." + field.first + ";";
    return js;
}

}  // namespace daigame

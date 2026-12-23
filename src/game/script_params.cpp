// Inspector values ("walkSpeed=2.2") turned into typed JavaScript, using the
// types the behaviour itself declares.
#include "script_params.hpp"

#include <cstdlib>
#include <cstring>
#include <vector>

namespace daigame {
namespace {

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
    // "let name = <literal>" - the declaration IS the field.
    std::string want = "let " + name;
    size_t d = src.find(want);
    if (d != std::string::npos) {
        size_t eq = src.find('=', d);
        size_t eol = src.find('\n', d);
        if (eq != std::string::npos && (eol == std::string::npos || eq < eol)) {
            size_t v = eq + 1;
            while (v < src.size() && (src[v] == ' ' || src[v] == '\t')) ++v;
            if (v < src.size()) {
                if (src[v] == '"' || src[v] == '\'') return "string";
                if (!src.compare(v, 4, "true") || !src.compare(v, 5, "false")) return "bool";
                if ((src[v] >= '0' && src[v] <= '9') || src[v] == '-' || src[v] == '.') return "float";
            }
        }
    }
    return std::string();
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

}  // namespace

std::string script_params_js(const char *code, size_t len, const std::string &inner) {
    if (inner.empty()) return std::string();
    std::string js = "var params = {";
    size_t pos = 0;
    while (pos < inner.size()) {
        size_t comma = inner.find(',', pos);
        std::string kv = inner.substr(pos, comma == std::string::npos ? comma : comma - pos);
        size_t eq = kv.find('=');
        if (eq != std::string::npos && eq > 0) {
            std::string key = kv.substr(0, eq), val = kv.substr(eq + 1);
            js += "\"" + key + "\":" + script_param_js(val, script_param_type(code, len, key)) + ",";
        }
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return js + "};";
}

}  // namespace daigame

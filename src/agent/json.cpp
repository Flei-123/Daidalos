#include "json.hpp"

#include <cmath>
#include <cstdio>

namespace daiagent {
namespace {

void write_string(std::string &out, const std::string &s) {
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
        } else out += (char)c;
    }
    out += '"';
}

// Short on purpose (an agent pays for every digit): integers as integers,
// everything else with six significant digits, which is float precision.
void write_number(std::string &out, double v) {
    if (!std::isfinite(v)) { out += "null"; return; }
    char buf[32];
    if (v == std::floor(v) && std::fabs(v) < 1e15) std::snprintf(buf, sizeof(buf), "%.0f", v);
    else std::snprintf(buf, sizeof(buf), "%.6g", v);
    out += buf;
}

}  // namespace

Json Json::vec3(const dai_vec3 &v) {
    Json a = array();
    a.push(v.x).push(v.y).push(v.z);
    return a;
}

Json Json::from(const daijson::Value *v) {
    if (!v) return Json();
    switch (v->type) {
    case daijson::Value::BOOL:   return Json(v->boolean);
    case daijson::Value::NUMBER: return Json(v->number);
    case daijson::Value::STRING: return Json(v->str);
    case daijson::Value::ARRAY: {
        Json a = array();
        for (const daijson::Value *item : v->items) a.push(from(item));
        return a;
    }
    case daijson::Value::OBJECT: {
        Json o = object();
        for (const daijson::Member &m : v->members) o.set(m.key, from(m.value));
        return o;
    }
    default: return Json();
    }
}

Json &Json::set(const std::string &key, Json value) {
    type_ = OBJECT;
    for (auto &m : members_)
        if (m.first == key) { m.second = std::move(value); return *this; }
    members_.emplace_back(key, std::move(value));
    return *this;
}

Json &Json::push(Json value) {
    type_ = ARRAY;
    members_.emplace_back(std::string(), std::move(value));
    return *this;
}

std::string Json::dump() const {
    std::string out;
    write(out);
    return out;
}

void Json::write(std::string &out) const {
    switch (type_) {
    case NUL:    out += "null"; return;
    case BOOL:   out += number_ != 0 ? "true" : "false"; return;
    case NUMBER: write_number(out, number_); return;
    case STRING: write_string(out, text_); return;
    case RAW:    out += text_; return;
    case ARRAY:
    case OBJECT:
        out += type_ == ARRAY ? '[' : '{';
        for (size_t i = 0; i < members_.size(); ++i) {
            if (i) out += ',';
            if (type_ == OBJECT) { write_string(out, members_[i].first); out += ':'; }
            members_[i].second.write(out);
        }
        out += type_ == ARRAY ? ']' : '}';
        return;
    }
}

}  // namespace daiagent

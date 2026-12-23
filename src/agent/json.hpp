// JSON values the agent tool answers with. Parsing is daijson (src/dai_json.hpp);
// this is the writing half.
#ifndef DAI_AGENT_JSON_HPP
#define DAI_AGENT_JSON_HPP

#include "dai_json.hpp"
#include "daidalos.h"

#include <string>
#include <utility>
#include <vector>

namespace daiagent {

class Json {
public:
    enum Type { NUL, BOOL, NUMBER, STRING, ARRAY, OBJECT, RAW };

    Json() = default;
    Json(bool v) : type_(BOOL), number_(v ? 1 : 0) {}
    Json(int v) : type_(NUMBER), number_(v) {}
    Json(unsigned v) : type_(NUMBER), number_(v) {}
    Json(long long v) : type_(NUMBER), number_((double)v) {}
    Json(unsigned long v) : type_(NUMBER), number_((double)v) {}
    Json(unsigned long long v) : type_(NUMBER), number_((double)v) {}
    Json(double v) : type_(NUMBER), number_(v) {}
    Json(const char *v) : type_(STRING), text_(v ? v : "") {}
    Json(const std::string &v) : type_(STRING), text_(v) {}

    static Json object() { Json j; j.type_ = OBJECT; return j; }
    static Json array() { Json j; j.type_ = ARRAY; return j; }
    static Json raw(const std::string &already_json) {
        Json j; j.type_ = RAW; j.text_ = already_json; return j;
    }
    static Json vec3(const dai_vec3 &v);
    static Json from(const daijson::Value *v);

    Json &set(const std::string &key, Json value);
    Json &push(Json value);
    size_t size() const { return members_.size(); }
    std::string dump() const;

private:
    void write(std::string &out) const;

    Type type_ = NUL;
    double number_ = 0;
    std::string text_;
    std::vector<std::pair<std::string, Json>> members_;   // key unused in arrays
};

}  // namespace daiagent

#endif

#include "face_order.hpp"

#include <cstdlib>
#include <sstream>

namespace daiagent {

namespace {

std::string known_names() {
    std::string out;
    for (const std::string &name : daiface::expression_names()) out += (out.empty() ? "" : ", ") + name;
    return out;
}

}  // namespace

Result face_order(const std::string &words, daiface::Order *out) {
    out->life = 0;
    std::istringstream list(words);
    for (std::string word; list >> word;) {
        const size_t split = word.find('=');
        const std::string name = word.substr(0, split);
        const float amount = split == std::string::npos ? 1.0f : (float)std::atof(word.c_str() + split + 1);
        const int channel = daiface::channel_named(name);
        if (channel >= 0) out->channels[(size_t)channel] += amount;
        else if (!daiface::add_expression(name, amount, &out->channels))
            return Result::fail(code::BAD_PARAM, "no expression or face channel is called '" + name + "' (expressions: " + known_names() +
                                                     "; channels: human.options kind=channels)");
    }
    return Result();
}

}  // namespace daiagent

#include "sky_stops.hpp"

#include <cmath>
#include <cstdio>

namespace dailand {
namespace {

bool read_stop(const std::string &text, dai_sky_stop *out) {
    int end = 0;
    const int read = std::sscanf(text.c_str(), "%f:%f,%f,%f%n", &out->up, &out->color.x, &out->color.y, &out->color.z, &end);
    return read == 4 && (size_t)end == text.size() && std::isfinite(out->up) && std::isfinite(out->color.x) &&
           std::isfinite(out->color.y) && std::isfinite(out->color.z);
}

}  // namespace

bool read_sky_stops(const char *text, dai_sky_stop out[DAI_SKY_STOPS], uint32_t *count, std::string *error) {
    *count = 0;
    std::string rest = text;
    while (!rest.empty()) {
        const size_t end = rest.find(';');
        const std::string one = rest.substr(0, end);
        rest = end == std::string::npos ? "" : rest.substr(end + 1);
        dai_sky_stop stop{};
        if (*count == DAI_SKY_STOPS) {
            *error = "a sky has at most " + std::to_string(DAI_SKY_STOPS) + " colours";
            return false;
        }
        if (!read_stop(one, &stop)) {
            *error = "sky colour not understood: '" + one + "' (up:r,g,b)";
            return false;
        }
        if (*count && !(stop.up > out[*count - 1].up)) {
            *error = "sky colours go from the horizon up: '" + one + "'";
            return false;
        }
        out[(*count)++] = stop;
    }
    return true;
}

}  // namespace dailand

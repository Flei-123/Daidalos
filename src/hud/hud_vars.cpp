// "Points: {score}" in a label, answered by whoever runs the scripts.
#include "hud_internal.hpp"

namespace {

dai_hud_var_fn g_var = nullptr;
void *g_var_user = nullptr;

}  // namespace

void dai_hud_vars(dai_hud_var_fn fn, void *user) {
    g_var = fn;
    g_var_user = user;
}

namespace daihud {

std::string expand_vars(dai_node n, const char *src) {
    std::string out;
    for (size_t i = 0; src[i];) {
        if (src[i] != '{') { out += src[i++]; continue; }
        size_t j = i + 1;
        while (src[j] && src[j] != '}' && src[j] != '{' && j - i < 64) ++j;
        if (src[j] != '}' || j == i + 1) { out += src[i++]; continue; }
        const std::string name(src + i + 1, src + j);
        char value[128] = { 0 };
        if (g_var && g_var(n, name.c_str(), value, sizeof(value), g_var_user)) out += value;
        else out.append(src + i, src + j + 1);      // unknown: leave it visible
        i = j + 1;
    }
    return out;
}

}  // namespace daihud

// Where this user's caches live: everything in there can be fetched or built again.
#ifndef DAI_CACHE_DIR_HPP
#define DAI_CACHE_DIR_HPP

#include <cstdlib>
#include <string>

namespace daicache {

inline std::string env(const char *name) {
    const char *value = std::getenv(name);
    return value ? value : "";
}

/* "" when the system names no home for it. */
inline std::string user_dir(const char *purpose) {
#ifdef _WIN32
    const std::string base = env("LOCALAPPDATA");
#else
    const std::string home = env("HOME"), xdg = env("XDG_CACHE_HOME");
    const std::string base = !xdg.empty() ? xdg : home.empty() ? "" : home + "/.cache";
#endif
    return base.empty() ? "" : base + "/daidalos/" + purpose;
}

} // namespace daicache

#endif

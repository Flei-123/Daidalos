#include "plan_rules.hpp"

namespace daifilm {
namespace direction {
namespace {

const std::vector<Genre> GENRES = {
    { "horror", 72, 5.0f, "style=moon", "vignette=0.35",
      { "size=wide angle=left height=eye move=push speed=2%" },
      { { "size=medium angle=back_left height=eye move=track speed=4%" },
        { "size=detail angle=right move=push speed=3%" },
        { "size=full angle=profile_left height=low move=static" },
        { "size=close angle=right height=high move=handheld" } },
      { "size=close angle=left height=low move=push speed=4%" },
      { "size=extreme_wide angle=back_right height=high move=pull speed=3%" } },
    { "action", 128, 2.5f, "style=hard", "",
      { "size=wide angle=profile_left height=low move=track speed=15%" },
      { { "size=close angle=left move=handheld speed=200%" },
        { "size=full angle=back_right height=knee move=push speed=8%" },
        { "size=medium angle=profile_right height=dutch move=handheld" },
        { "size=detail angle=right move=push speed=6%" } },
      { "size=medium angle=front height=low move=dolly_zoom speed=10%" },
      { "size=full angle=left height=low move=crane speed=14%" } },
    { "product", 100, 5.0f, "style=soft", "",
      { "size=detail angle=left height=high move=orbit speed=7" },
      { { "size=medium angle=profile_left height=eye move=orbit speed=6" },
        { "size=close angle=right height=high move=push speed=3%" },
        { "size=full angle=left height=low move=crane speed=8%" } },
      { "size=close angle=front height=low move=push speed=3%" },
      { "size=full angle=left height=eye move=pull speed=2%" } },
    { "dialogue", 96, 5.0f, "style=soft", "",
      { "size=full angle=0 move=push speed=2%" },
      { { "size=medium angle=left" }, { "size=close angle=right move=push speed=2%" },
        { "size=medium angle=profile_left" } },
      { "size=close angle=left move=push speed=3%" },
      { "size=wide angle=15 move=pull speed=2%" } },
    { "nature", 80, 6.0f, "", "",
      { "size=extreme_wide angle=left height=high move=push speed=2%" },
      { { "size=full angle=profile_right height=low move=track speed=4%" },
        { "size=close angle=left move=push speed=2%" },
        { "size=wide angle=right height=knee move=tilt speed=5%" },
        { "size=medium angle=profile_left move=pan speed=5%" } },
      { "size=full angle=front height=low move=crane speed=8%" },
      { "size=extreme_wide angle=back_left height=high move=pull speed=3%" } },
    { "mood", 70, 6.0f, "style=window", "vignette=0.25",
      { "size=wide angle=left move=push speed=2%" },
      { { "size=close angle=profile_left move=track speed=3%" },
        { "size=medium angle=back_right move=push speed=2%" },
        { "size=detail angle=right move=static" },
        { "size=full angle=left height=low move=crane speed=6%" } },
      { "size=close angle=left move=push speed=2%" },
      { "size=wide angle=right height=high move=pull speed=2%" } },
};

const struct { const char *mood, *light; } MOODS[] = {
    { "calm", "style=soft ratio=2" },
    { "happy", "style=soft ratio=2 color=warm" },
    { "tense", "style=rembrandt ratio=4" },
    { "dark", "style=moon ratio=8" },
    { "scary", "style=under ratio=8 color=cool" },
    { "epic", "style=rim ratio=4" },
    { "lonely", "style=window ratio=6" },
    { "mystery", "style=silhouette" },
};

}  // namespace

const Genre *genre_named(const std::string &name) {
    for (const Genre &g : GENRES)
        if (name == g.name) return &g;
    return nullptr;
}

std::string genre_words() {
    std::string out;
    for (const Genre &g : GENRES) out += (out.empty() ? "" : ", ") + std::string(g.name);
    return out;
}

const char *mood_light(const std::string &mood) {
    for (const auto &m : MOODS)
        if (mood == m.mood) return m.light;
    return nullptr;
}

std::string mood_words() {
    std::string out;
    for (const auto &m : MOODS) out += (out.empty() ? "" : ", ") + std::string(m.mood);
    return out;
}

}  // namespace direction
}  // namespace daifilm

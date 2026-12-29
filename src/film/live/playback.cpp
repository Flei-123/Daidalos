#include "playback.hpp"

#include "../blink.hpp"
#include "../moment.hpp"
#include "../parse.hpp"
#include "../speech.hpp"
#include "../stage.hpp"
#include "dai_vfs.h"
#include "handover.hpp"
#include "staging.hpp"

#include <algorithm>
#include <sstream>

namespace daifilm {
namespace {

// The player's own quality and edge smoothing stay; a film names them for rendering.
std::string without_render_settings(const std::string &text) {
    std::istringstream in(text);
    std::string pair, out;
    while (in >> pair)
        if (pair.rfind("quality=", 0) != 0 && pair.rfind("antialias=", 0) != 0) out += " " + pair;
    return out;
}

bool read_project_file(const std::string &path, std::string *text) {
    size_t length = 0;
    void *data = dai_vfs_read(path.c_str(), &length);
    if (!data) return false;
    text->assign((const char *)data, length);
    dai_vfs_free(data);
    return true;
}

// Recordings are the game's own business (kit.say), and what a key of the string table says is
// not known here.
bool words_move_mouths(Film *film, std::string *error) {
    auto &lines = film->speeches;
    lines.erase(std::remove_if(lines.begin(), lines.end(), [](const Speech &line) {
        return line.speaker.empty() || line.text.empty() || line.text[0] == '@';
    }), lines.end());
    for (Speech &line : lines) line.voice.clear();
    return let_speak(film, "", error);
}

}  // namespace

bool Playback::open(const std::string &path, std::string *error) {
    std::string text;
    if (!read_project_file(path, &text)) {
        *error = "no file '" + path + "'";
        return false;
    }
    if (!parse_film(text, &film_, error) || !words_move_mouths(&film_, error)) return false;
    std::stable_sort(film_.titles.begin(), film_.titles.end(),
                     [](const Title &a, const Title &b) { return a.start < b.start; });
    std::vector<Binding> check;
    for (const Shot &shot : film_.shots)
        if (!bind_shot(film_, shot, &check, error)) return false;
    return true;
}

void Playback::enter(int index) {
    const Shot &shot = film_.shots[index];
    std::string error;
    // cannot fail: open() has bound every shot against this scene
    if (!bind_shot(film_, shot, &bindings_, &error)) daigame::log("cutscene: %s", error.c_str());
    director_.forget();
    if (shot_ < 0) environment_ = environment_of(bindings_);
    shot_ = index;
    trail_.clear();
    float at[3] = { 0, 0, 0 };
    node_place(camera_word(bindings_, "follow", 0), at);
    anchor_ = { at[0], at[1], at[2] };
    heading_ = { 0, 0, 1 };
}

void Playback::write(double time) {
    const int index = (int)film_.shot_at(time);
    if (index != shot_) enter(index);
    const double local = time - film_.shots[index].start;
    apply_bindings(bindings_, environment_, local, local);
}

View Playback::shot_view(double time) const {
    const double local = time - film_.shots[shot_].start;
    const float aspect = (float)film_.width / (float)film_.height;
    const std::string followed = camera_word(bindings_, "follow", 0);
    const daigame::Camera base = director_.frames() ? director_.camera(local) : fallback_;
    if (followed.empty()) return film_view(bindings_, local, base, node_place, nullptr, aspect);
    Follow follow;
    float at[3] = { 0, 0, 0 };
    node_place(followed, at);
    follow.subject = { at[0], at[1], at[2] };
    follow.anchor = anchor_;
    follow.heading = trail_.heading();
    follow.jolt = trail_.jolt(local);
    for (const std::string &name : comma_names(camera_word(bindings_, "frame", local)))
        if (node_place(name, at)) follow.others.push_back({ at[0], at[1], at[2] });
    return film_view(bindings_, local, base, node_place, &follow, aspect);
}

daigame::Camera Playback::view(double time, const daigame::Camera &player) {
    const Shot &shot = film_.shots[shot_];
    const double local = time - shot.start;
    fallback_ = player;
    float at[3];
    const std::string followed = camera_word(bindings_, "follow", 0);
    if (!followed.empty() && node_place(followed, at)) trail_.sample({ at[0], at[1], at[2] }, {}, local);
    std::string error;
    if (shot.frame && !director_.frames() && !director_.solve(shot, film_, player.eye, &error))
        daigame::log("cutscene: %s", error.c_str());
    const View view = shot_view(time);
    focus_ = focus_text(view.camera, director_.frames() && !view.focus_named ? director_.focus(view.camera) : view.focus);
    daigame::Camera camera = view.camera;
    daigame::set_viewer(camera.eye);
    if (shot.from_player > 0) camera = hand_over(player, camera, local / shot.from_player);
    if (shot.to_player > 0)
        camera = hand_over(camera, player, 1 - (shot.end - time) / shot.to_player);
    return camera;
}

std::string Playback::effects(double time) const {
    const Shot &shot = film_.shots[shot_];
    std::string text = focus_ + " " + film_.effects + " " + shot.effects + effect_values(bindings_, time - shot.start);
    const float lids = lids_at(film_, time);
    if (lids > 0) text += " lids=" + std::to_string(lids);
    return without_render_settings(text);
}

std::vector<int> Playback::due_titles(double time) {
    std::vector<int> due;
    while (titles_told_ < film_.titles.size() && film_.titles[titles_told_].start <= time + 1e-6)
        due.push_back((int)titles_told_++);
    return due;
}

std::vector<int> Playback::due_sounds(double time) {
    std::vector<int> due;
    while (sounds_told_ < film_.sounds.size() && film_.sounds[sounds_told_].time <= time + 1e-6)
        due.push_back((int)sounds_told_++);
    return due;
}

}  // namespace daifilm

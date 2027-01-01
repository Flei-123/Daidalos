#include "playtest_milestones.hpp"

#include "game.hpp"

#include <cstdio>

namespace daiagent {
namespace {

// The words of a new goal fade in; a picture taken at once would miss them.
const uint64_t SETTLE_TICKS = 90;

std::string objective_name() {
    dai_node_desc node{};
    const dai_node id = daigame::goal().objective;
    if (id == DAI_INVALID_NODE || dai_doc_get(daigame::document(), id, &node) != DAI_OK) return "";
    return node.name;
}

}  // namespace

void Milestones::watch(uint64_t tick) {
    const std::string now = objective_name(), words = daigame::goal().words;
    if (!now.empty() && (now != objective_ || words != words_)) {
        objective_ = now;
        words_ = words;
        due_ = tick + SETTLE_TICKS;
    }
    if (due_ && tick >= due_) {
        record(tick);
        due_ = 0;
    }
}

void Milestones::record(uint64_t tick) {
    daijson::Json item = daijson::Json::object();
    item.set("tick", tick).set("objective", objective_).set("words", words_);
    if (!out_dir_.empty() && daigame::renderer() &&
        daigame::render_frame(daigame::game_camera(), 1.0f, true, true)) {
        char number[16];
        std::snprintf(number, sizeof(number), "%02d", ++count_);
        const std::string picture = out_dir_ + "/goal-" + number + "-" + objective_ + ".png";
        if (dai_render_write_png(daigame::renderer(), picture.c_str()) == DAI_OK) item.set("picture", picture);
    }
    list_.push(item);
}

}  // namespace daiagent

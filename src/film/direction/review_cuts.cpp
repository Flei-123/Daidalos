#include "review.hpp"

#include <cmath>

namespace daifilm {
namespace direction {
namespace {

const float SAME_BEARING = 30.0f;       // degrees the camera has to move between two shots of one subject
const float OTHER_SIZE = 1.35f;         // or the subject has to grow or shrink by this much
const float EXPOSURE_JUMP = 0.22f;

bool soft_cut(const Shot &before, const Shot &after) {
    return after.dissolve > 0 || after.fade_in > 0 || before.fade_out > 0 || after.blink > 0;
}

bool same_set_up(const ShotRecord &a, const ShotRecord &b) {
    if (a.subject.empty() || a.subject != b.subject || a.share <= 0 || b.share <= 0) return false;
    const float turn = std::fabs(std::remainder(a.bearing - b.bearing, 360.0f));
    const float size = a.share > b.share ? a.share / b.share : b.share / a.share;
    return turn < SAME_BEARING && size < OTHER_SIZE;
}

}  // namespace

void judge_sequence(const Film &film, const std::vector<ShotRecord> &records, Report &report) {
    std::string line;
    float side = 0;
    for (size_t i = 0; i < records.size(); ++i) {
        const ShotRecord &now = records[i];
        const Shot &shot = film.shots[i];
        if (!now.line.empty()) {
            if (now.line == line && now.line_side != side && !(shot.frame && shot.frame->other_side))
                report.add("axis", shot.name, shot.start,
                           "the camera crossed the line between the two, left and right swap: keep its side");
            line = now.line;
            side = now.line_side;
        }
        if (i == 0 || !now.seen || !records[i - 1].seen) continue;
        const ShotRecord &before = records[i - 1];
        if (same_set_up(before, now))
            report.add("repeat", shot.name, shot.start,
                       "almost the same picture as the shot before: change size= or turn angle= by 30 or more");
        if (!soft_cut(film.shots[i - 1], shot) && std::fabs(now.first_luma - before.last_luma) > EXPOSURE_JUMP)
            report.add("exposure", shot.name, shot.start,
                       "the brightness jumps at the cut: match env.exposure or fade");
    }
}

}  // namespace direction
}  // namespace daifilm

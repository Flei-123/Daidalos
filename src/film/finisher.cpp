#include "finisher.hpp"

#include <algorithm>

namespace daifilm {
namespace {

float smooth(double x) {
    const float u = (float)std::min(1.0, std::max(0.0, x));
    return u * u * (3 - 2 * u);
}

}  // namespace

bool Finisher::finish(const Plate &plate, Picture *out, std::string *error) {
    out->clear();
    if (plate.beneath) {
        beneath_[plate.index] = without_alpha(plate.rgba);
        return true;
    }
    *out = without_alpha(plate.rgba);
    const double time = plate.index / (double)film_.fps, frame = 1.0 / film_.fps;
    const Shot &shot = film_.shots[film_.shot_at(time)];
    const double local = time - shot.start, left = shot.end - time;
    const auto under = beneath_.find(plate.index);
    if (under != beneath_.end()) {
        crossfade(under->second, *out, smooth((local + frame / 2) / shot.dissolve), out);
        beneath_.erase(under);
    }
    if (!titles_.draw(time, film_.width, film_.height, out, error)) return false;
    // over the titles too: a fade is the last thing that happens to a picture
    if (shot.fade_in > 0) fade(out, smooth(local / shot.fade_in), shot.fade_in_from);
    if (shot.fade_out > 0) fade(out, smooth((left - frame) / shot.fade_out), shot.fade_out_to);
    return true;
}

}  // namespace daifilm

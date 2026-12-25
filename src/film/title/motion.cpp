#include "motion.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const float RISE = 0.34f, LIFT = 0.2f;                  // font sizes, coming and going
const float BLUR_IN = 0.14f, BLUR_OUT = 0.07f;          // sigma in font sizes
const double GROUND_TIME = 0.3;

float clamped(double v) { return (float)std::min(1.0, std::max(0.0, v)); }

float ease_out(float x) { return x >= 1 ? 1.0f : 1.0f - std::pow(2.0f, -10 * x); }

float smooth_step(float x) { return x * x * (3 - 2 * x); }

float arrived(const TitleStyle &style, int word, double local) {
    const double since = local - word * style.pace;
    if (style.enter.cut || style.enter_time <= 0) return since >= -1e-6 ? 1.0f : 0.0f;
    return ease_out(clamped(since / style.enter_time));
}

float left(const Title &title, double local) {
    const TitleStyle &style = title.style;
    if (style.exit.cut || style.exit_time <= 0) return 0;
    return smooth_step(clamped((local - (title.end - title.start - style.exit_time)) / style.exit_time));
}

}  // namespace

WordMotion word_motion(const Title &title, int word, double local) {
    const TitleStyle &style = title.style;
    const float in = arrived(style, word, local), out = left(title, local);
    WordMotion m;
    m.opacity = in * (1 - out);
    m.drop = (style.enter.rise ? (1 - in) * RISE : 0) - (style.exit.rise ? out * LIFT : 0);
    m.blur = (style.enter.blur ? (1 - in) * BLUR_IN : 0) + (style.exit.blur ? out * BLUR_OUT : 0);
    return m;
}

float ground_level(const Title &title, double local) {
    const float in = title.style.enter.cut ? 1.0f : clamped(local / GROUND_TIME);
    return in * (1 - left(title, local));
}

double readable_seconds(const Title &title, int words) {
    const TitleStyle &style = title.style;
    // a word can be read once it is half way through its entrance
    const double in = std::max(0, words - 1) * style.pace + (style.enter.cut ? 0 : style.enter_time / 2);
    return title.end - title.start - in - (style.exit.cut ? 0 : style.exit_time);
}

}  // namespace daifilm

#ifndef DAI_GAME_PART_REFRESH_HPP
#define DAI_GAME_PART_REFRESH_HPP

namespace daigame {

// reflections_changed: the part brought or took reflection boxes, and taking
// the probes again costs a slow picture, so only then.
void refresh_after_parts(bool reflections_changed);

}  // namespace daigame
#endif

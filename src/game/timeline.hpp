// The one record of a run: what was fed into the game, and at which tick.
// Script heaps cannot be snapshotted, so every "state" (rewind, replay, save
// game, a bot's finding) is rebuilt by feeding the same inputs in again.
#ifndef DAI_GAME_TIMELINE_HPP
#define DAI_GAME_TIMELINE_HPP

#include "dai_json_write.hpp"
#include "gamepad.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace daigame {

struct InputEvent {
    enum Kind { KEY, MOUSE, EVAL, PAD, UI };
    uint64_t tick = 0;
    Kind kind = KEY;
    std::string text;       // key name or code
    bool down = false;
    double dx = 0, dy = 0;
    int buttons = 0;
    // PAD: what is analog on the gamepad; its buttons are KEY events.
    bool connected = false;
    float axes[PAD_AXIS_COUNT] = { 0 };
};

// Events before the cursor are applied, the ones behind it are the recorded
// future left over from a rewind.
class Timeline {
public:
    // A new input replaces the recorded future: the run has branched off.
    void record(const InputEvent &event);
    // The next pending event due at `tick` or earlier, else nullptr.
    const InputEvent *take_due(uint64_t tick);
    void rewind() { cursor_ = 0; }
    void replace(std::vector<InputEvent> events) { events_ = std::move(events); cursor_ = 0; }
    const std::vector<InputEvent> &events() const { return events_; }
    size_t pending() const { return events_.size() - cursor_; }

private:
    std::vector<InputEvent> events_;
    size_t cursor_ = 0;
};

daijson::Json event_to_json(const InputEvent &event);
InputEvent event_from_json(const daijson::Value *value);

}  // namespace daigame

#endif

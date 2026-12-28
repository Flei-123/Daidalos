#include "timeline.hpp"

#include <cstdio>

namespace daigame {
namespace {

const char *const KIND_NAMES[] = { "key", "mouse", "eval", "pad", "ui" };

// The writer rounds to six digits; a replayed mouse delta must be bit exact.
daijson::Json exact(double v) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.17g", v);
    return daijson::Json::raw(text);
}

}  // namespace

void Timeline::record(const InputEvent &event) {
    events_.resize(cursor_);
    events_.push_back(event);
    ++cursor_;
}

const InputEvent *Timeline::take_due(uint64_t tick) {
    if (cursor_ >= events_.size() || events_[cursor_].tick > tick) return nullptr;
    return &events_[cursor_++];
}

daijson::Json event_to_json(const InputEvent &event) {
    daijson::Json out = daijson::Json::object();
    out.set("tick", event.tick).set("kind", KIND_NAMES[event.kind]);
    if (event.kind == InputEvent::KEY) out.set("key", event.text).set("down", event.down);
    if (event.kind == InputEvent::EVAL) out.set("code", event.text);
    if (event.kind == InputEvent::UI) out.set("action", event.text);
    if (event.kind == InputEvent::MOUSE)
        out.set("dx", exact(event.dx)).set("dy", exact(event.dy)).set("buttons", event.buttons);
    if (event.kind == InputEvent::PAD) {
        daijson::Json axes = daijson::Json::array();
        for (float v : event.axes) axes.push(exact(v));
        out.set("connected", event.connected).set("axes", axes);
    }
    return out;
}

InputEvent event_from_json(const daijson::Value *value) {
    InputEvent event;
    event.tick = (uint64_t)value->num_at("tick", 0);
    const std::string kind = value->str_at("kind");
    if (kind == "eval") {
        event.kind = InputEvent::EVAL;
        event.text = value->str_at("code");
    } else if (kind == "ui") {
        event.kind = InputEvent::UI;
        event.text = value->str_at("action");
    } else if (kind == "mouse") {
        event.kind = InputEvent::MOUSE;
        event.dx = value->num_at("dx", 0);
        event.dy = value->num_at("dy", 0);
        event.buttons = value->int_at("buttons", 0);
    } else if (kind == "pad") {
        event.kind = InputEvent::PAD;
        const daijson::Value *connected = value->get("connected"), *axes = value->get("axes");
        event.connected = connected && connected->boolean;
        for (size_t i = 0; axes && i < axes->size() && i < PAD_AXIS_COUNT; ++i)
            event.axes[i] = (float)axes->at(i)->num();
    } else {
        event.text = value->str_at("key");
        const daijson::Value *down = value->get("down");
        event.down = down && down->boolean;
    }
    return event;
}

}  // namespace daigame

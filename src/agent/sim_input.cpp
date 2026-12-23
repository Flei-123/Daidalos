#include "sim_input.hpp"

#include "key_names.hpp"

namespace daiagent {
namespace {

Result check_key(const std::string &name) {
    uint32_t codes[2];
    if (daigame::key_codes(name.c_str(), codes)) return Result();
    return Result::fail(code::BAD_PARAM, "unknown key '" + name + "'");
}

void send_key(const std::string &name, bool down) {
    Recorded r{ current_tick(), Recorded::KEY, name };
    r.down = down;
    apply(r);
}

void send_mouse(double dx, double dy, int buttons) {
    Recorded r{ current_tick(), Recorded::MOUSE, std::string() };
    r.dx = dx;
    r.dy = dy;
    r.buttons = buttons;
    apply(r);
}

}  // namespace

Result InputPlan::parse(const Args &args) {
    if (const daijson::Value *input = args.raw("input")) {
        for (const daijson::Value *item : input->items) {
            Key key{ item->int_at("tick", 0), item->str_at("key"), true };
            const daijson::Value *down = item->get("down");
            if (down) key.down = down->boolean;
            Result known = check_key(key.name);
            if (!known.ok) return known;
            keys_.push_back(key);
        }
    }
    if (const daijson::Value *hold = args.raw("hold")) {
        for (const daijson::Value *item : hold->items) {
            Result known = check_key(item->string());
            if (!known.ok) return known;
            hold_.push_back(item->string());
        }
    }
    if (const daijson::Value *mouse = args.raw("mouse")) {
        if (mouse->size() < 2) return Result::fail(code::BAD_PARAM, "mouse is [dx,dy,buttons]");
        has_mouse_ = true;
        mouse_dx_ = mouse->at(0)->num();
        mouse_dy_ = mouse->at(1)->num();
        mouse_buttons_ = mouse->size() > 2 ? mouse->at(2)->integer(0) : 0;
    }
    return Result();
}

void InputPlan::before_tick(int offset) const {
    if (offset == 0) {
        for (const std::string &name : hold_) send_key(name, true);
        if (has_mouse_) send_mouse(mouse_dx_, mouse_dy_, mouse_buttons_);
    }
    for (const Key &key : keys_)
        if (key.offset == offset) send_key(key.name, key.down);
}

void InputPlan::finish() const {
    for (const std::string &name : hold_) send_key(name, false);
    if (has_mouse_) send_mouse(0, 0, 0);
}

void InputPlan::run(int from, int to) const {
    for (int i = from; i < to; ++i) {
        before_tick(i);
        daigame::step();
    }
}

std::vector<Param> join_params(std::vector<Param> a, const std::vector<Param> &b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<Param> session_params() {
    return { { "project", STRING, false, "project directory (default: the running one, DAI_PROJECT)" },
             { "scene", STRING, false, "scene relative to the project" },
             { "seed", INTEGER, false, "random seed of a newly started run (default 1)" } };
}

std::vector<Param> input_params() {
    return { { "input", ARRAY, false, "[{tick, key, down}] with tick counted from this call" },
             { "hold", ARRAY, false, "keys held down for the whole call, e.g. [\"w\",\"space\"]" },
             { "mouse", ARRAY, false, "[dx,dy,buttons] mouse movement per tick" } };
}

}  // namespace daiagent

// Scripted input for a stretch of ticks, shared by every command that steps.
#ifndef DAI_AGENT_SIM_INPUT_HPP
#define DAI_AGENT_SIM_INPUT_HPP

#include "session.hpp"

#include "gamepad.hpp"

#include <vector>

namespace daiagent {

class InputPlan {
public:
    // Reads `input`, `hold` and `mouse` from the arguments.
    Result parse(const Args &args);
    // Applies what is due before the tick at `offset` (0 based) is simulated.
    void before_tick(int offset) const;
    // Releases held keys after the last tick.
    void finish() const;
    // Steps `from`..`to` (exclusive) with the plan applied.
    void run(int from, int to) const;

private:
    struct Key { int offset; std::string name; bool down; };
    std::vector<Key> keys_;
    std::vector<std::string> hold_;
    bool has_mouse_ = false;
    double mouse_dx_ = 0, mouse_dy_ = 0;
    int mouse_buttons_ = 0;
    bool has_pad_ = false;
    daigame::PadState pad_;
};

// The parameters parse() understands, for a command's description.
std::vector<Param> input_params();
std::vector<Param> session_params();
std::vector<Param> join_params(std::vector<Param> a, const std::vector<Param> &b);

}  // namespace daiagent

#endif

// What the bot was sent to do, in the order the game asked for it: when, and with
// `out_dir` what the player saw then. A human reads the pictures to judge guidance.
#ifndef DAI_AGENT_PLAYTEST_MILESTONES_HPP
#define DAI_AGENT_PLAYTEST_MILESTONES_HPP

#include "dai_json_write.hpp"

#include <cstdint>
#include <string>

namespace daiagent {

class Milestones {
public:
    explicit Milestones(const std::string &out_dir) : out_dir_(out_dir) {}
    // once per tick
    void watch(uint64_t tick);
    const daijson::Json &list() const { return list_; }

private:
    void record(uint64_t tick);
    std::string out_dir_, objective_, words_;
    daijson::Json list_ = daijson::Json::array();
    uint64_t due_ = 0;          // 0: nothing waits for its picture
    int count_ = 0;
};

}  // namespace daiagent

#endif

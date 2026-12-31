// Pictures prepared on worker threads before they are asked for. The thread that asks only
// waits, so it can go on drawing the loading picture.
#ifndef DAI_GPUTEX_AHEAD_HPP
#define DAI_GPUTEX_AHEAD_HPP

#include "prepare.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace gputex {

class Ahead {
public:
    Ahead();
    ~Ahead();
    Ahead(const Ahead &) = delete;
    Ahead &operator=(const Ahead &) = delete;

    /* A key already waiting is not made twice. */
    void announce(const std::string &key, std::function<Prepared()> make);
    /* The result for `key`, calling `idle` every few milliseconds until it is there. False if
     * it was never announced or has been taken already. */
    bool take(const std::string &key, Prepared *out, const std::function<void()> &idle);
    /* Forgets what nobody took. */
    void clear();
    void progress(uint32_t *taken, uint32_t *announced) const;

private:
    struct Job {
        std::function<Prepared()> make;
        Prepared made;
        bool started = false, done = false, dropped = false;
    };
    void work();
    std::shared_ptr<Job> next_job();       // with lock_ held, null = nothing to do now

    mutable std::mutex lock_;
    std::condition_variable work_, finished_;
    std::map<std::string, std::shared_ptr<Job>> jobs_;
    std::deque<std::shared_ptr<Job>> queue_;
    std::shared_ptr<Job> wanted_;          // somebody waits for it: made next, whatever the budget
    size_t held_ = 0;                      // bytes made and not yet taken
    uint32_t taken_ = 0, announced_ = 0;
    size_t running_ = 0;                   // being made right now
    bool stop_ = false;
    std::vector<std::thread> pool_;
};

} // namespace gputex

#endif

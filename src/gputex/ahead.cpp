#include "ahead.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <chrono>

namespace gputex {

namespace {

const unsigned MAX_PICTURES_AT_ONCE = 4;       // each needs some 200 MB while it is made
// Finished pictures wait here for the upload; past this the workers pause.
const size_t HELD_BUDGET = 256u << 20;
const auto IDLE_STEP = std::chrono::milliseconds(5);

} // namespace

Ahead::Ahead() {
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    // One core stays with the thread that draws the loading picture.
    const unsigned spare = std::max(1u, daipar::workers() - 1);
    const unsigned count = std::min(MAX_PICTURES_AT_ONCE, spare);
    for (unsigned i = 0; i < count; ++i) pool_.emplace_back(&Ahead::work, this);
#endif
}

Ahead::~Ahead() {
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    work_.notify_all();
    for (std::thread &t : pool_) t.join();
}

void Ahead::announce(const std::string &key, std::function<Prepared()> make) {
    {
        std::lock_guard<std::mutex> hold(lock_);
        std::shared_ptr<Job> &job = jobs_[key];
        if (job) return;
        job = std::make_shared<Job>();
        job->make = std::move(make);
        queue_.push_back(job);
        ++announced_;
    }
    work_.notify_one();
}

std::shared_ptr<Ahead::Job> Ahead::next_job() {
    std::shared_ptr<Job> job;
    if (wanted_ && !wanted_->started) job = wanted_;
    else if (held_ < HELD_BUDGET && !queue_.empty()) job = queue_.front();
    if (!job) return job;
    queue_.erase(std::remove(queue_.begin(), queue_.end(), job), queue_.end());
    job->started = true;
    return job;
}

void Ahead::work() {
    std::unique_lock<std::mutex> hold(lock_);
    while (!stop_) {
        const std::shared_ptr<Job> job = next_job();
        if (!job) {
            work_.wait(hold);
            continue;
        }
        // Pictures made side by side split the cores and the last ones get them all: a fixed
        // share leaves cores idle, no share at all makes the loading picture stutter.
        const size_t side_by_side = std::min(pool_.size(), ++running_ + queue_.size());
        daipar::thread_share() = (unsigned)((daipar::workers() + side_by_side - 1) / side_by_side);
        hold.unlock();
        Prepared made = job->make();
        hold.lock();
        --running_;
        job->make = nullptr;            // and with it the copy of the file
        if (job->dropped) continue;
        job->made = std::move(made);
        job->done = true;
        held_ += job->made.texture.bytes.size();
        finished_.notify_all();
    }
}

bool Ahead::take(const std::string &key, Prepared *out, const std::function<void()> &idle) {
    std::unique_lock<std::mutex> hold(lock_);
    const auto found = jobs_.find(key);
    if (found == jobs_.end()) return false;
    const std::shared_ptr<Job> job = found->second;
    if (pool_.empty()) {
        job->made = job->make();
        job->done = true;
        held_ += job->made.texture.bytes.size();
        queue_.erase(std::remove(queue_.begin(), queue_.end(), job), queue_.end());
    }
    wanted_ = job;
    work_.notify_all();
    while (!job->done) {
        finished_.wait_for(hold, IDLE_STEP);
        hold.unlock();
        idle();
        hold.lock();
    }
    wanted_.reset();
    held_ -= job->made.texture.bytes.size();
    *out = std::move(job->made);
    jobs_.erase(key);
    ++taken_;
    work_.notify_all();
    return true;
}

void Ahead::clear() {
    std::lock_guard<std::mutex> hold(lock_);
    for (const auto &entry : jobs_) entry.second->dropped = true;
    jobs_.clear();
    queue_.clear();
    wanted_.reset();
    held_ = 0;
    taken_ = announced_ = 0;
}

void Ahead::progress(uint32_t *taken, uint32_t *announced) const {
    std::lock_guard<std::mutex> hold(lock_);
    *taken = taken_;
    *announced = announced_;
}

} // namespace gputex

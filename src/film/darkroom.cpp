#include "darkroom.hpp"

namespace daifilm {
namespace {

const size_t MOST_WAITING = 4;      // a picture in 4K takes 33 MB

}  // namespace

Darkroom::Darkroom(const Film &film, Titles &titles, Encoder &encoder)
    : finisher_(film, titles), encoder_(encoder), thread_([this] { work(); }) {}

Darkroom::~Darkroom() { stop(true); }

void Darkroom::stop(bool at_once) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
        if (at_once) waiting_.clear();
    }
    changed_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool Darkroom::take(Plate &&plate, std::string *error) {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock, [&] { return failed_ || waiting_.size() < MOST_WAITING; });
    if (failed_) {
        *error = problem_;
        return false;
    }
    waiting_.push_back(std::move(plate));
    lock.unlock();
    changed_.notify_all();
    return true;
}

bool Darkroom::close(std::string *error) {
    stop(false);
    if (failed_) *error = problem_;
    return !failed_;
}

void Darkroom::work() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!failed_) {
        changed_.wait(lock, [&] { return closed_ || !waiting_.empty(); });
        if (waiting_.empty()) return;
        const Plate plate = std::move(waiting_.front());
        waiting_.pop_front();
        lock.unlock();
        changed_.notify_all();
        const bool done = develop(plate);
        lock.lock();
        failed_ = !done;
    }
    lock.unlock();
    changed_.notify_all();
}

bool Darkroom::develop(const Plate &plate) {
    Picture picture;
    {
        const Stopwatch finishing(&spent_.finish);
        if (!finisher_.finish(plate, &picture, &problem_)) return false;
    }
    const Stopwatch encoding(&spent_.encode);
    return picture.empty() || encoder_.add(picture, &problem_);
}

}  // namespace daifilm

// Long work on a thread of its own while the calling thread keeps a loading picture moving.
#ifndef DAI_BESIDE_HPP
#define DAI_BESIDE_HPP

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace dai {

/* `step` is called again and again on this thread until `work` is done; `work` must not touch
 * what `step` uses. The browser build runs `work` right here. */
template <class Work, class Step>
void run_beside(const Work &work, const Step &step) {
#ifdef __EMSCRIPTEN__
    work();
#else
    std::mutex mutex;
    std::condition_variable ended;
    bool done = false;
    std::thread worker([&] {
        work();
        const std::lock_guard<std::mutex> lock(mutex);
        done = true;
        ended.notify_one();
    });
    std::unique_lock<std::mutex> lock(mutex);
    while (!ended.wait_for(lock, std::chrono::milliseconds(2), [&] { return done; })) {
        lock.unlock();
        step();
        lock.lock();
    }
    lock.unlock();
    worker.join();
#endif
}

}  // namespace dai

#endif

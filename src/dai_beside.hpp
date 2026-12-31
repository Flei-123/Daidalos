// Long work on a thread of its own while the calling thread keeps a loading picture moving.
#ifndef DAI_BESIDE_HPP
#define DAI_BESIDE_HPP

#include <atomic>
#include <chrono>
#include <thread>

namespace dai {

/* `step` is called again and again on this thread until `work` is done; `work` must not touch
 * what `step` uses. The browser build runs `work` right here. */
template <class Work, class Step>
void run_beside(const Work &work, const Step &step) {
#ifdef __EMSCRIPTEN__
    work();
#else
    std::atomic<bool> done{ false };
    std::thread worker([&] { work(); done = true; });
    while (!done) {
        step();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    worker.join();
#endif
}

}  // namespace dai

#endif

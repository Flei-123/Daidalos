// Runs independent rows on several cores.
//
// The rule that keeps results identical on any number of cores: row `y` writes
// only what belongs to row `y` and reads nothing another row writes. No sums
// across rows, no shared counters.
#ifndef DAI_PARALLEL_HPP
#define DAI_PARALLEL_HPP

#include <atomic>
#include <cstdlib>
#include <thread>
#include <vector>

namespace daipar {

const unsigned MAX_WORKERS = 16;

inline std::atomic<unsigned> &forced_workers() {
    static std::atomic<unsigned> n{ 0 };
    return n;
}
/* 0 goes back to one worker per core. Tests use it to compare core counts. */
inline void set_workers(unsigned n) { forced_workers() = n; }

/* DAI_THREADS=n limits it from outside. */
inline unsigned workers() {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    return 1;
#else
    unsigned n = forced_workers();
    if (!n) {
        const char *env = std::getenv("DAI_THREADS");
        if (env && *env) n = (unsigned)std::strtoul(env, nullptr, 10);
    }
    if (!n) n = std::thread::hardware_concurrency();
    if (!n) n = 1;
    return n < MAX_WORKERS ? n : MAX_WORKERS;
#endif
}

/* How many threads work started by this thread may use, 0 = all. For threads that run side by
 * side and would otherwise each take every core. */
inline unsigned &thread_share() {
    static thread_local unsigned n = 0;
    return n;
}

/* Calls fn(row) once for every row in [0, rows), in no particular order.
 * `block` rows are handed out at a time: enough work to be worth the handover,
 * little enough that no core sits idle at the end. */
template <class Fn>
void for_rows(int rows, const Fn &fn, int block = 8) {
    const int blocks = (rows + block - 1) / block;
    unsigned count = workers();
    if (thread_share() && thread_share() < count) count = thread_share();
    if ((int)count > blocks) count = blocks > 0 ? (unsigned)blocks : 1;
    std::atomic<int> next{ 0 };
    auto work = [&] {
        // the cores are taken: rows within rows stay on their thread
        const unsigned share_before = thread_share();
        if (count > 1) thread_share() = 1;
        for (int b = next++; b < blocks; b = next++) {
            const int end = (b + 1) * block < rows ? (b + 1) * block : rows;
            for (int y = b * block; y < end; ++y) fn(y);
        }
        thread_share() = share_before;
    };
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < count; ++i) pool.emplace_back(work);
    work();
    for (std::thread &t : pool) t.join();
}

} // namespace daipar

#endif

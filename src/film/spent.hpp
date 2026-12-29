// Where the time of a film goes: one clock per kind of work, in seconds. The clocks of
// the graphics card and of the thread that finishes pictures run beside the others.
#ifndef DAI_FILM_SPENT_HPP
#define DAI_FILM_SPENT_HPP

#include <chrono>
#include <string>
#include <vector>

namespace daifilm {

struct Spent {
    double play = 0;        // the game up to the moment: ticks, scripts, tracks
    double draw = 0;        // preparing frames, and waiting while the card has enough of them
    double fetch = 0;       // waiting for finished pictures
    double finish = 0;      // dissolves, titles, fades
    double encode = 0;      // handing the pictures to the encoder, which holds back when it is slower
    struct Pass {
        std::string name;
        double seconds;
    };
    std::vector<Pass> gpu;  // what the graphics card did, pass by pass

    void add_gpu(const std::string &name, double seconds) {
        for (Pass &pass : gpu)
            if (pass.name == name) {
                pass.seconds += seconds;
                return;
            }
        gpu.push_back({ name, seconds });
    }
};

// Adds the time it lives to one of the clocks.
class Stopwatch {
public:
    explicit Stopwatch(double *clock) : clock_(clock), start_(std::chrono::steady_clock::now()) {}
    ~Stopwatch() { *clock_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count(); }
    Stopwatch(const Stopwatch &) = delete;
    Stopwatch &operator=(const Stopwatch &) = delete;

private:
    double *clock_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace daifilm

#endif

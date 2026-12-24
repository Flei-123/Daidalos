// What a run of frames cost: the median of the whole frame and of every GPU
// pass. One definition for `dai perf`, tools/scene_shot and tools/hall.
#ifndef DAI_FRAME_TIMES_HPP
#define DAI_FRAME_TIMES_HPP

#include "dai_render.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

class FrameTimes {
public:
    struct Pass {
        std::string name;
        std::vector<double> ms;
    };

    // Call after every frame. The frame time is the distance between two calls:
    // the CPU works on the next frame while the GPU draws this one, so neither
    // of them alone says how many pictures a second there are.
    void take(dai_renderer *r) {
        const auto now = std::chrono::steady_clock::now();
        if (started_) frame_.push_back(std::chrono::duration<double, std::milli>(now - last_).count());
        last_ = now;
        started_ = true;
        ++frames_;
        double ms = dai_render_last_gpu_ms(r);
        if (ms < 0) return;     // no frame has left the GPU yet, or it cannot say
        gpu_.push_back(ms);
        for (uint32_t i = 0; const char *name = dai_render_gpu_pass(r, i, &ms); ++i) pass(name).ms.push_back(ms);
    }

    bool empty() const { return !frames_; }
    double gpu() const { return gpu_.empty() ? -1.0 : median(gpu_); }
    double frame() const { return median(frame_); }
    const std::vector<Pass> &passes() const { return passes_; }

    static double median(std::vector<double> v) {
        if (v.empty()) return 0;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }

    void print() const {
        std::printf("gpu %.3f ms  frame %.3f ms  (median of %zu)", gpu(), frame(), frames_);
        for (const Pass &p : passes_) std::printf("  %s %.3f", p.name.c_str(), median(p.ms));
        std::printf("\n");
    }

private:
    Pass &pass(const char *name) {
        for (Pass &p : passes_)
            if (p.name == name) return p;
        passes_.push_back({ name, {} });
        return passes_.back();
    }

    std::chrono::steady_clock::time_point last_;
    bool started_ = false;
    size_t frames_ = 0;
    std::vector<double> gpu_, frame_;
    std::vector<Pass> passes_;
};

#endif

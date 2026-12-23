// Runs one behaviour in each language over the same 1000 objects and prints the
// median time per frame. The `sum` column must be identical, except on the
// get/set_position row, which keeps the position in a float.
//
//   ./run.sh
#include "script.hpp"
#include "world.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <dlfcn.h>
#include <functional>
#include <vector>

namespace {

const int WARMUP_FRAMES = 30;
const int FRAMES = 600;
const float DT = 1.0f / 60.0f;

typedef void (*FrameFn)(const dai_native_api *, dai_nentity, float);

bool measure(const char *label, const std::function<bool()> &frame) {
    std::vector<double> ms;
    bench::world.reset();
    for (int i = 0; i < WARMUP_FRAMES + FRAMES; ++i) {
        auto start = std::chrono::steady_clock::now();
        if (!frame()) return false;
        std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
        if (i >= WARMUP_FRAMES) ms.push_back(took.count());
    }
    std::sort(ms.begin(), ms.end());
    std::printf("%-22s median %.4f ms/frame   sum %.6f\n", label, ms[ms.size() / 2], bench::world.sum());
    return true;
}

bool measure_library(const char *label, const char *path, const dai_native_api &api) {
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!library) { std::fprintf(stderr, "%s\n", dlerror()); return false; }
    FrameFn frame = (FrameFn)dlsym(library, "dai_behaviour_frame");
    if (!frame) { std::fprintf(stderr, "%s has no dai_behaviour_frame\n", path); return false; }
    return measure(label, [&] {
        for (int i = 0; i < bench::OBJECTS; ++i) frame(&api, (dai_nentity)i, DT);
        return true;
    });
}

}  // namespace

int main(int argc, char **argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: host <cpp.so> <cpp_position.so> <firn.so> <behaviour.js>\n");
        return 2;
    }
    const dai_native_api api = bench::make_api();
    bool ok = measure_library("cpp", argv[1], api);
    ok = measure_library("firn", argv[3], api) && ok;
    ok = measure_library("cpp get/set_position", argv[2], api) && ok;
    bench::Script *script = bench::script_load(argv[4]);
    if (!script) return 1;
    ok = measure("quickjs", [&] { return bench::script_frame(script, DT); }) && ok;
    bench::script_free(script);
    return ok ? 0 : 1;
}

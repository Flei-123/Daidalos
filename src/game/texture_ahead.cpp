// Compressing the textures of a scene takes many seconds the first time (src/gputex/). Loading does
// that on every core (loading.cpp); while a scene runs, a few quiet threads do it for all the others.
#include "game_state.hpp"

#include "../dai_parallel.hpp"
#include "../gputex/cache.hpp"
#include "dai_gltf.h"
#include "dai_vfs.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <set>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

namespace daigame {
namespace {

const unsigned QUIET_SHARE = 4;     // one core in so many
const char MODEL[] = ".glb", SCENE[] = ".daidalos", ASSETS[] = "assets/";

bool ends_with(const std::string &text, const std::string &end) {
    return text.size() >= end.size() && !text.compare(text.size() - end.size(), end.size(), end);
}

std::string read_text(const std::string &path) {
    size_t size = 0;
    void *bytes = dai_vfs_read(path.c_str(), &size);
    std::string text(bytes ? (const char *)bytes : "", bytes ? size : 0);
    dai_vfs_free(bytes);
    return text;
}

// Every "<path>.glb" a scene file names, as it lies in the project.
std::vector<std::string> models_named(const std::string &text) {
    std::vector<std::string> out;
    for (size_t at = text.find(MODEL); at != std::string::npos; at = text.find(MODEL, at + 1)) {
        const size_t before = text.find_last_of(" \t\r\n\"", at);
        const size_t from = before == std::string::npos ? 0 : before + 1;
        out.push_back(ASSETS + text.substr(from, at + sizeof(MODEL) - 1 - from));
    }
    return out;
}

std::vector<std::string> files_ending(const char *end) {
    const uint32_t LONGEST = 512, count = dai_vfs_list(nullptr, 0, 0);
    std::vector<char> names((size_t)count * LONGEST);
    dai_vfs_list(names.data(), count, LONGEST);
    std::vector<std::string> out;
    for (uint32_t i = 0; i < count; ++i) {
        const std::string name = &names[(size_t)i * LONGEST];
        if (ends_with(name, end)) out.push_back(name);
    }
    return out;
}

// "scenes/deck.daidalos" -> "deck", which is how the doors of another scene name it.
std::string stem_of(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    const size_t from = slash == std::string::npos ? 0 : slash + 1;
    return path.substr(from, path.size() - from - (sizeof(SCENE) - 1));
}

// All models of the project, those behind the doors of `scene` first.
std::vector<std::string> models_by_need(const std::string &scene) {
    const std::string here = read_text(scene);
    std::vector<std::string> scenes = files_ending(SCENE), out;
    std::stable_partition(scenes.begin(), scenes.end(), [&](const std::string &s) { return here.find(stem_of(s)) != std::string::npos; });
    std::set<std::string> known;
    for (const std::string &s : scenes)
        for (const std::string &model : models_named(read_text(s)))
            if (known.insert(model).second) out.push_back(model);
    return out;
}

// Whatever a model keeps beside itself is found when it is loaded.
int no_sidecar(const char *, const void **, size_t *, void *) { return 0; }

void step_back() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, 0, 15);   // of this thread only, on Linux
#endif
}

class QuietWork {
public:
    ~QuietWork() { stop(); }

    // The newest order counts; what is done is not done again.
    void want(const dai_renderer *renderer, const std::vector<std::string> &models) {
        std::lock_guard<std::mutex> lock(mutex_);
        renderer_ = renderer;
        waiting_.clear();
        for (const std::string &m : models) if (!done_.count(m)) waiting_.push_back(m);
        std::reverse(waiting_.begin(), waiting_.end());
        if (!threads_.empty()) return;
        stopping_ = false;
        const unsigned count = std::max(1u, daipar::workers() / QUIET_SHARE);
        for (unsigned i = 0; i < count; ++i) threads_.emplace_back([this] { run(); });
    }

    void stop() {
        stopping_ = true;
        for (std::thread &t : threads_) t.join();
        threads_.clear();
        done_.clear();
    }

private:
    bool take(std::string *model) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (waiting_.empty()) return false;
        *model = waiting_.back();
        waiting_.pop_back();
        done_.insert(*model);
        return true;
    }

    void run() {
        step_back();
        daipar::thread_share() = 1;
        const auto go_on = [](void *work) -> int { return !((const QuietWork *)work)->stopping_; };
        std::string model;
        while (!stopping_ && take(&model)) {
            size_t size = 0;
            void *const bytes = dai_vfs_read(model.c_str(), &size);
            dai_gltf_keep_pictures(renderer_, bytes, size, no_sidecar, go_on, this);
            dai_vfs_free(bytes);
        }
    }

    const dai_renderer      *renderer_ = nullptr;   // the same as long as threads run
    std::mutex               mutex_;
    std::vector<std::string> waiting_;      // the next one last
    std::set<std::string>    done_;
    std::vector<std::thread> threads_;
    std::atomic<bool>        stopping_{ false };
};

QuietWork &quiet_work() {
    static QuietWork work;
    return work;
}

bool worth_it() {
#ifdef __EMSCRIPTEN__
    return false;                       // no threads, and nothing kept between two visits
#else
    return state().renderer && !gputex::cache_dir().empty();
#endif
}

}  // namespace

void prepare_all_textures() {
    if (!state().renderer) return;
    const size_t root = sizeof(ASSETS) - 1;
    for (const std::string &file : files_ending(".daimat"))
        if (!file.compare(0, root, ASSETS)) project_material(file.substr(root));
    const auto go_on = [](void *) -> int { return 1; };
    for (const std::string &model : files_ending(MODEL)) {
        size_t size = 0;
        void *const bytes = dai_vfs_read(model.c_str(), &size);
        dai_gltf_keep_pictures(state().renderer, bytes, size, no_sidecar, go_on, nullptr);
        dai_vfs_free(bytes);
    }
}

void prepare_other_scenes() {
    if (state().options.prepare_ahead && worth_it()) quiet_work().want(state().renderer, models_by_need(state().scene_path));
}

void stop_preparing() { quiet_work().stop(); }

}  // namespace daigame

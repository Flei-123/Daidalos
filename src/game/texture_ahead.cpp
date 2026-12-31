// Compressing the textures of a scene takes many seconds the first time
// (src/gputex/), and reading them back still a good part of one. So every core
// does it at once before a scene shows, and compresses those of all other scenes
// on a few quiet threads while the game runs.
#include "game_state.hpp"

#include "../dai_parallel.hpp"
#include "../gltf_pictures.hpp"
#include "../gputex/cache.hpp"
#include "../gputex/ready.hpp"
#include "../gputex/surface.hpp"
#include "dai_vfs.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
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

const unsigned QUIET_SHARE = 4;         // one core in so many
const int    SOON = 300;                // ms after which loading shows how far it is
const float  TEXTURES_SHARE = 0.9f;     // of loading for the first time; the rest is putting models on the card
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

std::vector<daigltf::Picture> pictures_in(const std::string &model) {
    size_t size = 0;
    void *bytes = dai_vfs_read(model.c_str(), &size);
    std::vector<daigltf::Picture> pictures = daigltf::pictures_of(bytes, size);
    dai_vfs_free(bytes);
    return pictures;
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
    void want(const std::vector<std::string> &models) {
        std::lock_guard<std::mutex> lock(mutex_);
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
        daipar::alone() = true;
        std::string model;
        while (!stopping_ && take(&model))
            for (const daigltf::Picture &p : pictures_in(model)) {
                if (stopping_) return;
                gputex::make_ready(p.file.data(), p.file.size(), p.use);
            }
    }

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
    return state().renderer && dai_render_texture_blocks(state().renderer) && !gputex::cache_dir().empty();
#endif
}

// The models of the running scene that are not loaded yet.
std::vector<std::string> models_missing() {
    std::set<std::string> files;
    for (dai_node n : all_nodes(state().doc)) {
        dai_node_desc node{};
        if (dai_doc_get(state().doc, n, &node) != DAI_OK || !node.asset[0]) continue;
        const std::string file = ASSETS + std::string(node.asset, std::strcspn(node.asset, "#"));
        if (ends_with(file, MODEL) && !state().models.count(file)) files.insert(file);
    }
    return std::vector<std::string>(files.begin(), files.end());
}

// On every core. A window is told how far it is, or the system calls it hung.
void make_all(const std::vector<const daigltf::Picture *> &pictures) {
    std::atomic<int> done{ 0 };
    std::atomic<bool> finished{ false };
    const auto make = [&] {
        daipar::for_rows((int)pictures.size(), [&](int i) {
            const daigltf::Picture &p = *pictures[(size_t)i];
            gputex::make_ready_now(p.file.data(), p.file.size(), p.use);
            ++done;
        }, 1);
        finished = true;
    };
    const auto &tell = state().options.loading;
    if (!tell) return make();
    std::thread work(make);
    const auto begun = std::chrono::steady_clock::now();
    while (!finished) {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        if (std::chrono::steady_clock::now() - begun < std::chrono::milliseconds(SOON)) continue;
        tell(TEXTURES_SHARE * (float)done / (float)std::max<size_t>(pictures.size(), 1));
    }
    work.join();
}

}  // namespace

void prepare_scene_textures() {
    if (!worth_it()) return;
    const std::vector<std::string> models = models_missing();
    std::vector<std::vector<daigltf::Picture>> per_model(models.size());
    daipar::for_rows((int)models.size(), [&](int i) { per_model[(size_t)i] = pictures_in(models[(size_t)i]); }, 1);
    std::vector<const daigltf::Picture *> pictures;
    for (const auto &list : per_model) for (const daigltf::Picture &p : list) pictures.push_back(&p);
    // the largest first, or the last core works on one while the others wait
    std::sort(pictures.begin(), pictures.end(), [](const daigltf::Picture *a, const daigltf::Picture *b) { return a->file.size() > b->file.size(); });
    make_all(pictures);
}

void release_scene_textures() { gputex::ready_clear(); }

void prepare_other_scenes() {
    if (state().options.prepare_ahead && worth_it()) quiet_work().want(models_by_need(state().scene_path));
}

void stop_preparing() { quiet_work().stop(); }

}  // namespace daigame

#include "session.hpp"

#include "dai_project.h"

#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <unistd.h>

namespace daiagent {
namespace {

Session g_session;

// Saves of one session: flat files written by the script store.
void remove_save_dir(const std::string &dir) {
    if (dir.empty()) return;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *entry = readdir(d))
            if (entry->d_name[0] != '.') std::remove((dir + "/" + entry->d_name).c_str());
        closedir(d);
    }
    rmdir(dir.c_str());
}

std::string make_save_dir() {
    const char *base = std::getenv("TMPDIR");
    std::string pattern = std::string(base && *base ? base : "/tmp") + "/dai-save-XXXXXX";
    return mkdtemp(&pattern[0]) ? pattern : std::string();
}

std::string default_scene(const std::string &project, std::string *error) {
    char err[256] = { 0 };
    dai_project *p = dai_project_open(project.c_str(), err, sizeof(err));
    if (!p) { *error = err; return std::string(); }
    std::string path = dai_project_scene_path(p);
    const std::string root = std::string(dai_project_path(p)) + "/";
    dai_project_close(p);
    if (path.compare(0, root.size(), root) == 0) path = path.substr(root.size());
    return path;
}

void fnv(uint64_t *hash, const void *data, size_t n) {
    const unsigned char *bytes = (const unsigned char *)data;
    for (size_t i = 0; i < n; ++i) { *hash ^= bytes[i]; *hash *= 1099511628211ull; }
}

}  // namespace

Session &session() { return g_session; }

Result resolve_scene(const Args &args, SceneRef *out) {
    const char *env = std::getenv("DAI_PROJECT");
    out->project = args.str("project", g_session.running ? g_session.ref.project
                                                         : std::string(env ? env : ""));
    if (out->project.empty())
        return Result::fail(code::PROJECT, "no project: pass project=<dir> or set DAI_PROJECT");
    while (out->project.size() > 1 && out->project.back() == '/') out->project.pop_back();
    if (!dai_project_is_valid(out->project.c_str()))
        return Result::fail(code::PROJECT, "'" + out->project + "' is not a daidalos project");
    const bool same = g_session.running && g_session.ref.project == out->project;
    out->scene = args.str("scene", same ? g_session.ref.scene : std::string());
    if (out->scene.empty()) {
        std::string error;
        out->scene = default_scene(out->project, &error);
        if (out->scene.empty()) return Result::fail(code::PROJECT, error);
    }
    return Result();
}

void stop_session() {
    if (!g_session.running) return;
    daigame::stop();
    dai_vfs_unmount_all();
    remove_save_dir(g_session.save_dir);
    g_session = Session();
}

Result start_session(const SceneRef &ref, uint32_t seed, uint32_t width, uint32_t height) {
    stop_session();
    if (dai_vfs_mount_dir(ref.project.c_str(), 0) != DAI_OK)
        return Result::fail(code::PROJECT, dai_vfs_last_error());
    Session &s = g_session;
    s.ref = ref;
    s.seed = seed;
    s.save_dir = make_save_dir();
    daigame::Options options;
    options.project_dir = ref.project;
    options.scene = ref.scene;
    options.save_dir = s.save_dir;
    options.width = width;
    options.height = height;
    options.render = true;
    options.load_audio = true;
    options.deterministic = true;
    options.seed = seed;
    std::string error;
    bool started = daigame::start(options, &error);
    if (!started && error.rfind("renderer failed", 0) == 0) {
        // No Vulkan device: everything but pictures still works.
        s.render_error = error;
        options.render = false;
        started = daigame::start(options, &error);
    }
    s.running = true;
    if (!started) {
        stop_session();
        return Result::fail(code::SCENE, error);
    }
    daigame::begin_play();
    return Result();
}

Result ensure_session(const Args &args) {
    SceneRef ref;
    Result resolved = resolve_scene(args, &ref);
    if (!resolved.ok) return resolved;
    if (g_session.running && g_session.ref.path() == ref.path()) return Result();
    return start_session(ref, (uint32_t)args.integer("seed", 1), 0, 0);
}

Param effects_param() {
    return { "effects", STRING, false,
             "render effects for this call, e.g. \"quality=high occlusion=gtao depth_of_field=on\"" };
}

Result apply_effects(const Args &args) {
    std::string error;
    if (daigame::override_effects(args.str("effects"), &error)) return Result();
    return Result::fail(code::BAD_PARAM, error + " (names: docs/RENDERING.md)");
}

uint64_t current_tick() { return dai_current_tick(daigame::world()); }

void apply(const Recorded &input) {
    switch (input.kind) {
    case Recorded::KEY:
        daigame::set_key(input.text.c_str(), input.down);
        break;
    case Recorded::MOUSE:
        daigame::set_mouse(input.dx, input.dy, input.buttons);
        break;
    case Recorded::EVAL: {
        std::string json, error;
        daigame::eval(input.text, &json, &error);
        break;
    }
    }
    g_session.recording.push_back(input);
}

std::string state_checksum() {
    uint64_t hash = 1469598103934665603ull;
    const uint64_t physics = dai_checksum(daigame::world());
    fnv(&hash, &physics, sizeof(physics));
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> nodes(dai_doc_count(doc));
    if (!nodes.empty()) dai_doc_nodes(doc, nodes.data(), (uint32_t)nodes.size());
    for (dai_node n : nodes) {
        dai_vec3 pos{};
        dai_quat rot{ 0, 0, 0, 1 };
        daigame::live_transform(n, &pos, &rot);
        fnv(&hash, &pos, sizeof(pos));
        fnv(&hash, &rot, sizeof(rot));
    }
    char text[20];
    std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)hash);
    return text;
}

Json new_errors() {
    const std::vector<daigame::ScriptError> &all = daigame::script_errors();
    Json list = Json::array();
    for (size_t i = g_session.errors_reported; i < all.size(); ++i) {
        const daigame::ScriptError &e = all[i];
        Json item = Json::object();
        item.set("script", e.script).set("phase", e.phase).set("tick", e.tick);
        if (e.line) item.set("file", e.file).set("line", e.line);
        item.set("message", e.message.substr(0, e.message.find('\n')));
        list.push(item);
    }
    g_session.errors_reported = all.size();
    return list;
}

}  // namespace daiagent

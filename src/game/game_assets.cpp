// Models come out of the VFS, not the editor's asset layer: a shipped game has
// no folders to mount and nothing in it ever changes.
#include "game_state.hpp"
#include "loading.hpp"

#include "dai_material.h"

#include <algorithm>

namespace daigame {
namespace {

// glTF buffers and images that live beside the .gltf. The bytes have to stay
// alive until the import returns, which is what the little holder is for.
std::vector<void *> g_sidecar_hold;
int sidecar_read(const char *uri, const void **out_bytes, size_t *out_size, void *user) {
    const std::string *base = (const std::string *)user;
    std::string p = join_rel(*base, uri ? uri : "");
    size_t n = 0;
    void *b = dai_vfs_read(p.c_str(), &n);
    if (!b) return 0;
    g_sidecar_hold.push_back(b);
    *out_bytes = b;
    *out_size = n;
    return 1;
}

// "model.glb#lid" is one object of the model, or what has that material, "model.glb#lid,box" are two.
std::string strip_selector(const std::string &path, std::string *node_name) {
    size_t h = path.find('#');
    if (h == std::string::npos) { if (node_name) node_name->clear(); return path; }
    if (node_name) *node_name = path.substr(h + 1);
    return path.substr(0, h);
}

void free_sidecars() {
    for (void *held : g_sidecar_hold) dai_vfs_free(held);
    g_sidecar_hold.clear();
}

dai_material shared_material(const char *name, void *) { return project_material(name); }

// The scene goes on with the plain shape in its place, so it is said where every command looks.
void asset_failed(const std::string &path, const std::string &why) {
    if (state().failed_assets.insert(path).second) record_script_error(path, "asset", why);
}

// What "#name" may say for a model, objects and materials, as far as it fits a line.
std::string names_in(const dai_model *m) {
    std::set<std::string> names;
    for (uint32_t i = 0; i < dai_model_node_count(m); ++i) {
        names.insert(dai_model_node_at(m, i)->name);
        names.insert(dai_model_material_name(m, i));
    }
    names.erase("");
    std::string out;
    size_t left = 12;
    for (const std::string &name : names) {
        if (!left--) return out + ", ...";
        out += (out.empty() ? "" : ", ") + name;
    }
    return out;
}

namespace {

// A model is megabytes: read on this thread it stops the loading picture. `why`: filled when
// it fails, the reader's last error belongs to its thread.
void *read_model_file(const std::string &file, size_t *size, std::string *why = nullptr) {
    void *bytes = nullptr;
    load_beside([&] {
        bytes = dai_vfs_read(file.c_str(), size);
        if (!bytes && why) *why = dai_vfs_last_error();
    });
    return bytes;
}

}  // namespace

dai_model *asset_model(const std::string &file) {
    auto it = state().models.find(file);
    if (it != state().models.end()) return it->second;
    if (!state().renderer) return nullptr;
    if (state().failed_assets.count(file)) return nullptr;

    size_t n = 0;
    std::string why;
    void *bytes = read_model_file(file, &n, &why);
    if (!bytes) {
        asset_failed(file, why.c_str());
        return nullptr;
    }
    char err[256] = { 0 };
    std::string base = dir_of(file);
    g_sidecar_hold.clear();
    dai_model *m = dai_gltf_load_memory(state().renderer, bytes, n, sidecar_read, &base, err, sizeof(err));
    free_sidecars();
    dai_vfs_free(bytes);
    if (!m) {
        asset_failed(file, err);
        return nullptr;
    }
    dai_model_wear_shared(m, shared_material, nullptr);
    log("asset '%s': %u pieces", file.c_str(), dai_model_node_count(m));
    state().models[file] = m;
    return m;
}

}  // namespace

// Matches dai_asset_resolve_fn. Same contract as dai_assets_resolve: fill up
// to `max`, return how many the asset HAS, 0 means "fall back to the shape".
uint32_t resolve_asset(const char *path, dai_render_part *out, uint32_t max, void *) {
    if (!path || !*path) return 0;
    std::string sel;
    const std::string file = "assets/" + strip_selector(path, &sel);     // nodes name it below assets/
    dai_model *m = asset_model(file);
    if (!m) return 0;

    auto write = [&](const dai_model_node *nd, uint32_t at) {
        if (!out || at >= max) return;
        out[at].mesh = nd->mesh;
        out[at].material = nd->material;
        out[at].position = nd->position;
        out[at].rotation = nd->rotation;
        out[at].scale = nd->scale;
    };
    if (!sel.empty()) {
        uint32_t found = 0;
        for (size_t at = 0, end; at <= sel.size(); at = end + 1) {
            end = std::min(sel.find(',', at), sel.size());
            const std::string wanted = sel.substr(at, end - at);
            const dai_model_node *nd = dai_model_find(m, wanted.c_str());
            if (!nd) {                     // a typo must not draw the wrong object
                asset_failed(path, "nothing in it is called '" + wanted + "', it has " + names_in(m));
                return 0;
            }
            write(nd, found++);
        }
        return found;
    }
    uint32_t count = dai_model_node_count(m);
    for (uint32_t i = 0; i < count; ++i) {
        const dai_model_node *nd = dai_model_node_at(m, i);
        if (nd) write(nd, i);
    }
    return count;
}

bool prewarm_asset(const char *asset) {
    std::string selected;
    const std::string file = "assets/" + strip_selector(asset, &selected);
    if (!state().renderer || state().models.count(file) || state().failed_assets.count(file)) return false;
    return asset_model(file) != nullptr;
}

std::vector<dai_render_part> model_parts(const char *asset) {
    std::vector<dai_render_part> parts(resolve_asset(asset, nullptr, 0, nullptr));
    if (!parts.empty()) resolve_asset(asset, parts.data(), (uint32_t)parts.size(), nullptr);
    return parts;
}

void announce_asset(const std::string &file) {
    if (state().models.count(file) || state().failed_assets.count(file)) return;
    size_t n = 0;
    void *bytes = read_model_file(file, &n);
    if (!bytes) return;             // the load says so
    std::string base = dir_of(file);
    g_sidecar_hold.clear();
    dai_gltf_announce(state().renderer, bytes, n, sidecar_read, &base);
    free_sidecars();
    dai_vfs_free(bytes);
}

std::string asset_file(const std::string &asset) {
    return "assets/" + strip_selector(asset, nullptr);     // nodes name it below assets/
}

void add_worn_materials(std::set<std::string> *names) {
    for (const auto &entry : state().models) {
        const uint32_t count = dai_model_node_count(entry.second);
        for (uint32_t i = 0; i < count; ++i) {
            const char *name = dai_model_material_name(entry.second, i);
            if (dai_matfile_is_file(name)) names->insert(name);
        }
    }
}

void release_assets(const std::set<std::string> &keep) {
    State &g = state();
    for (auto it = g.models.begin(); it != g.models.end();) {
        dai_model *model = it->second;
        if (keep.count(it->first)) {
            ++it;
            continue;
        }
        // Keyed by address, which the next model may get again.
        for (auto gait = g.gaits.begin(); gait != g.gaits.end();)
            gait = gait->first.first == model ? g.gaits.erase(gait) : std::next(gait);
        if (g.renderer) dai_model_release(g.renderer, model);
        else dai_model_free(model);
        dai_render_loading_step(g.renderer);
        it = g.models.erase(it);
    }
    g.failed_assets.clear();    // what did not fit before may fit now
}

}  // namespace daigame

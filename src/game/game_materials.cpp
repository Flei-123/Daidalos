// .daimat materials and blockout meshes: the same seams the editor uses, fed
// from the VFS.
#include "game_state.hpp"

#include "dai_ext.h"
#include "dai_material.h"
#include "dai_material_host.inl"
#include "dai_blockout_host.inl"

namespace daigame {
namespace {

// Counting living nodes walks the whole node map, so it is not asked every
// frame.
const uint64_t COUNT_REFRESH_FRAMES = 30;
// A rebuild costs ~9 ms; a running game spawns and retires nodes all the time,
// so rebuilds are spaced instead of following every change.
const uint64_t REBUILD_SPACING_FRAMES = 120;

int vfs_read(const char *path, void **out, size_t *len, void *) {
    if (!path || !out || !len) return 0;
    size_t n = 0;
    void *bytes = dai_vfs_read(path, &n);
    if (!bytes) return 0;
    *out = bytes;
    *len = n;
    return 1;
}

void vfs_release(void *bytes, void *) { if (bytes) dai_vfs_free(bytes); }

dai_ext_host make_host() {
    State &g = state();
    MaterialCache &cache = g.materials;
    if (cache.assets_dir.empty())
        cache.assets_dir = g.options.project_dir.empty() ? std::string("assets")
                                                         : g.options.project_dir + "/assets";
    dai_ext_host h{};
    h.doc = g.doc;
    h.sync = g.sync;
    h.scene = g.scene;
    h.renderer = g.renderer;
    h.assets_dir = cache.assets_dir.c_str();
    if (g.options.project_dir.empty()) {      // exported game: archive, no files
        h.read = vfs_read;
        h.release = vfs_release;
    }
    return h;
}

void rebuild(uint32_t node_count) {
    State &g = state();
    MaterialCache &cache = g.materials;
    cache.nodes = node_count;
    cache.blockout_dirty = true;
    cache.painted.clear();
    cache.stale = false;
    cache.resolved.clear();
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, n);
        if (!record || !record->materials[0]) continue;
        const dai_node_desc &d = *record;
        std::string first = d.materials;
        const size_t semi = first.find(';');
        if (semi != std::string::npos) first = first.substr(0, semi);
        if (!dai_matfile_is_file(first.c_str())) continue;
        const dai_material m = project_material(first);
        if (!m) continue;
        cache.painted.push_back(std::make_pair(n, m));
        const dai_entity e = dai_doc_sync_entity(g.sync, n);
        if (e) dai_scene_set_material(g.scene, e, m);
    }
    if (cache.reported) return;
    cache.reported = true;
    log("materials: %zu objects painted from %zu distinct materials (%s)",
        cache.painted.size(), cache.resolved.size(),
        g.options.project_dir.empty() ? "archive" : "folder");
}

// A respawned entity wears the default material again.
void reapply() {
    State &g = state();
    for (const auto &painted : g.materials.painted) {
        const dai_entity e = dai_doc_sync_entity(g.sync, painted.first);
        if (e) dai_scene_set_material(g.scene, e, painted.second);
    }
}

}  // namespace

void apply_materials(bool entities_changed) {
    State &g = state();
    if (!g.renderer) return;
    MaterialCache &cache = g.materials;
    const dai_ext_host h = make_host();
    if ((cache.count_frame++ % COUNT_REFRESH_FRAMES) == 0 || cache.cached_count == 0)
        cache.cached_count = dai_doc_count(g.doc);
    const bool resized = cache.cached_count != cache.nodes &&
                         (cache.frame % REBUILD_SPACING_FRAMES) == 0;
    if (cache.stale || resized) rebuild(cache.cached_count);
    else if (entities_changed) reapply();
    ++cache.frame;
    // Blockout meshes depend on the shape, which a game does not change while
    // it moves things around.
    if (cache.blockout_dirty) {
        dai_blockout_host_sync(&h);
        cache.blockout_dirty = false;
    }
}

void prewarm_material(const std::string &list) {
    const std::string first = list.substr(0, list.find(';'));
    if (dai_matfile_is_file(first.c_str())) project_material(first);
}

// Resolving stat()s the .daimat and its maps, which takes up to a millisecond on Windows, and
// decals ask in every picture. A file that is not there is asked for again: it may still appear.
dai_material project_material(const std::string &name) {
    std::map<std::string, dai_material> &resolved = state().materials.resolved;
    const auto known = resolved.find(name);
    if (known != resolved.end()) return known->second;
    const dai_ext_host h = make_host();
    const dai_material found = dai_material_host_for(&h, name);
    if (found) resolved[name] = found;
    return found;
}

// A .daimat as a layer of the terrain, which knows a colour with a picture.
bool material_as_layer(const std::string &name, dai_terrain_layer *layer) {
    const dai_ext_host h = make_host();
    if (!dai_matfile_is_file(name.c_str()) || !dai_material_host_for(&h, name)) return false;
    for (const dai_material_host_entry &known : g_material_host_cache) {
        if (known.rel != name) continue;
        layer->color = known.file.color;
        const dai_material_host_maps maps = dai_material_host_load_maps(&h, known.file, nullptr);
        layer->texture = maps.base;
        layer->normal = maps.normal;
        layer->bumps = known.file.normal_strength;
        layer->orm = maps.orm;
        layer->tile = known.file.triplanar_scale;
        layer->roughness = known.file.roughness;
    }
    return true;
}

void announce_material(const std::string &name) {
    const dai_ext_host h = make_host();
    dai_material_host_announce(&h, name);
}

void release_materials(const std::set<std::string> &keep) {
    state().materials.resolved.clear();
    if (state().renderer) dai_material_host_keep(state().renderer, keep);
}

// Blockout meshes belong to nodes of the run that is being thrown away.
void release_blockouts() {
    State &g = state();
    for (const auto &entry : daiblockhost::g_built)
        if (g.renderer && entry.second.has_mesh) dai_render_mesh_destroy(g.renderer, entry.second.mesh);
    daiblockhost::g_built.clear();
}

// The seam caches are keyed by node id and renderer handle, both of which are
// reused by the next session.
void reset_seam_caches() {
    daiblockhost::g_built.clear();
    g_material_host_cache.clear();
    g_material_host_textures.clear();
    g_material_host_renderer = nullptr;
    state().materials.resolved.clear();
}

}  // namespace daigame

// Scene loading through the VFS, with prefab expansion.
#include "game_state.hpp"

#include <cmath>
#include <cstdio>

namespace daigame {
namespace {

// Copies every node of `src` under `parent` in `dst`. The same rule the
// editor's loader uses: ids belong to the document they live in, and the
// copies must NOT keep the prefab reference or a reload would expand them
// again, forever.
static uint32_t graft(dai_doc *dst, const dai_doc *src, dai_node parent) {
    std::vector<dai_node> ids((size_t)dai_doc_count(src));
    if (ids.empty()) return 0;
    dai_doc_nodes(src, ids.data(), (uint32_t)ids.size());
    std::unordered_map<dai_node, dai_node> map;
    uint32_t made = 0;
    for (size_t i = 0; i < ids.size(); ++i) {         // parents come first
        dai_node_desc rec{};
        if (dai_doc_get(src, ids[i], &rec) != DAI_OK) continue;
        rec.prefab[0] = 0;
        dai_node p = parent;
        if (rec.parent) {
            auto it = map.find(rec.parent);
            if (it != map.end()) p = it->second;
        }
        rec.parent = p;
        dai_node made_id = dai_doc_add(dst, &rec);
        if (!made_id) continue;
        map[ids[i]] = made_id;
        ++made;
    }
    return made;
}



// Loads a scene THROUGH THE VFS, expanding prefab instances the way
// dai_doc_load does on disk. dai_doc_from_text deliberately does not expand
// them - only a load knows what directory the references are relative to - so
// the runtime has to do that part itself against the archive.
bool load_scene_vfs(dai_doc *doc, const std::string &vpath, int depth,
                           std::vector<std::string> &open_files, char *err, size_t err_len) {
    if (depth > 8) {
        std::snprintf(err, err_len, "prefabs nested more than 8 deep");
        return false;
    }
    for (size_t i = 0; i < open_files.size(); ++i)
        if (open_files[i] == vpath) {
            std::snprintf(err, err_len, "'%s' contains itself", vpath.c_str());
            return false;
        }

    size_t n = 0;
    void *bytes = dai_vfs_read(vpath.c_str(), &n);
    if (!bytes) {
        std::snprintf(err, err_len, "%s", dai_vfs_last_error());
        return false;
    }
    char perr[256] = { 0 };
    dai_result r = dai_doc_from_text(doc, (const char *)bytes, n, perr, sizeof(perr));
    dai_vfs_free(bytes);
    if (r != DAI_OK) {
        std::snprintf(err, err_len, "%s: %s", vpath.c_str(), perr);
        return false;
    }

    std::string base = dir_of(vpath);
    std::vector<dai_node> ids((size_t)dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    open_files.push_back(vpath);
    for (size_t i = 0; i < ids.size(); ++i) {
        dai_node_desc rec{};
        if (dai_doc_get(doc, ids[i], &rec) != DAI_OK || !rec.prefab[0]) continue;
        std::string full = join_rel(base, rec.prefab);
        dai_doc *sub = dai_doc_create();
        if (!sub) continue;
        char serr[256] = { 0 };
        // A missing prefab is not fatal: the instance node stays, obviously
        // empty, rather than taking the whole game down at the player's.
        if (load_scene_vfs(sub, full, depth + 1, open_files, serr, sizeof(serr)))
            graft(doc, sub, ids[i]);
        else
            log("prefab '%s': %s", full.c_str(), serr);
        dai_doc_destroy(sub);
    }
    open_files.pop_back();
    return true;
}

}  // namespace

std::string dir_of(const std::string &p) {
    size_t sl = p.find_last_of('/');
    return sl == std::string::npos ? std::string() : p.substr(0, sl);
}

std::string join_rel(const std::string &base, const std::string &rel) {
    if (rel.empty() || base.empty()) return rel;
    if (rel[0] == '/') return rel.substr(1);
    return base + "/" + rel;
}

std::vector<dai_node> all_nodes(const dai_doc *doc) {
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    return ids;
}

bool load_scene(dai_doc *doc, const std::string &vpath, std::string *error) {
    char err[512] = { 0 };
    std::vector<std::string> open_files;
    if (load_scene_vfs(doc, vpath, 0, open_files, err, sizeof(err))) return true;
    if (error) *error = err;
    return false;
}

// A blockout node carries its SHAPE (blockout.size), but its collision/cull
// box stays at the document default of 0.5 m unless an editor widget touched
// it. The scene layer culls by that box, so a 13x26 m floor whose centre sits
// outside the frustum vanishes - which is exactly what happened here: walls
// (centre in view) drew, the floor did not. Fixing it up once at load is the
// same thing the inspector does when the size is dragged.
void fix_blockout_extents(dai_doc *doc) {
    if (!doc) return;
    uint32_t n = dai_doc_count(doc);
    std::vector<dai_node> ids(n);
    if (n) dai_doc_nodes(doc, ids.data(), n);
    uint32_t fixed = 0;
    for (dai_node id : ids) {
        const dai_node_desc *record = dai_doc_peek(doc, id);
        if (!record) continue;
        dai_node_desc r = *record;
        if (!r.blockout) continue;
        dai_vec3 half{ r.blockout_size.x * 0.5f, r.blockout_size.y * 0.5f,
                       r.blockout_size.z * 0.5f };
        if (half.x <= 0 || half.y <= 0 || half.z <= 0) continue;
        if (std::fabs(half.x - r.half_extent.x) < 1e-4f &&
            std::fabs(half.y - r.half_extent.y) < 1e-4f &&
            std::fabs(half.z - r.half_extent.z) < 1e-4f) continue;
        r.half_extent = half;
        dai_doc_set(doc, id, &r);
        ++fixed;
    }
    if (fixed) log("blockout: %u cull boxes taken from blockout.size", fixed);
}

}  // namespace daigame

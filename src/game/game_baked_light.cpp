// Puts the light of a scene on (src/light/README.md): the pictures go to the
// renderer, and every piece that stands where it was lit wears a copy of its
// mesh with light-map UVs.
#include "game_state.hpp"
#include "light/light_merge.hpp"

#include <cmath>

#include "dai_baked_light.h"

#include <cmath>

namespace daigame {
namespace {

using dailight::BakedLight;
using dailight::ChartedMesh;
using dailight::LitPart;

const uint32_t MAX_PIECES = 256;

bool read_file(const std::string &path, BakedLight *out) {
    if (!dai_vfs_exists(path.c_str())) return false;
    size_t size = 0;
    void *bytes = dai_vfs_read(path.c_str(), &size);
    std::string error = bytes ? "" : dai_vfs_last_error();
    const bool ok = bytes && dailight::read_light(static_cast<const uint8_t *>(bytes), size, out, &error);
    if (bytes) dai_vfs_free(bytes);
    if (!ok) log("baked light '%s': %s", path.c_str(), error.c_str());
    return ok;
}

void upload(const BakedLight &light) {
    std::vector<dai_light_rect> rects(light.parts.size());
    for (size_t i = 0; i < rects.size(); ++i) {
        const LitPart &p = light.parts[i];
        rects[i] = dai_light_rect{ { p.uv_scale[0], p.uv_scale[1] }, { p.uv_offset[0], p.uv_offset[1] },
                                   (float)p.page, {} };
    }
    dai_baked_light b{};
    b.page_size = light.page_size;
    b.pages = light.pages;
    b.irradiance = light.irradiance.data();
    b.direction = light.direction.data();
    b.rects = rects.data();
    b.rect_count = (uint32_t)rects.size();
    for (int i = 0; i < 3; ++i) b.probe_count[i] = light.probes.count[i];
    b.probe_origin = light.probes.origin;
    b.probe_spacing = light.probes.spacing;
    b.probes = light.probes.values.data();
    std::vector<uint32_t> group_irradiance;
    std::vector<float> group_probes;
    for (const dailight::LightGroup &group : light.groups) {
        group_irradiance.insert(group_irradiance.end(), group.irradiance.begin(), group.irradiance.end());
        group_probes.insert(group_probes.end(), group.probes.begin(), group.probes.end());
    }
    b.group_count = (uint32_t)light.groups.size();
    b.group_irradiance = group_irradiance.data();
    b.group_probes = group_probes.empty() ? nullptr : group_probes.data();
    if (dai_render_baked_light(state().renderer, &b) != DAI_OK)
        log("baked light: %s", dai_render_last_error(state().renderer));
}

void release_charted() {
    WornLight &baked = state().baked;
    for (dai_mesh mesh : baked.meshes)
        if (mesh) dai_render_mesh_destroy(state().renderer, mesh);
    baked.meshes.clear();
}

const float UNTURNED = 0.99999f;    // |w| of a quaternion that turns by nothing

// The scene's own light and that of every part that is here, as one. Who is here is
// decided now; the merging itself runs when and where `how` says.
std::future<BakedLight> merge_of_the_parts(std::launch how) {
    State &g = state();
    std::vector<dailight::PlacedLight> placed;
    std::vector<std::shared_ptr<const BakedLight>> held;
    if (g.baked.own.key) placed.push_back({ &g.baked.own, {}, 0 });
    for (const Part &part : g.run.parts.list) {
        if (part.stage != PartStage::READY || !part.source.light) continue;
        dai_vec3 at{}, size{ 1, 1, 1 };
        dai_quat turn{ 0, 0, 0, 1 };
        dai_doc_world_transform(g.doc, part.anchor, &at, &turn, &size);
        if (std::fabs(turn.w) < UNTURNED || size.x != 1 || size.y != 1 || size.z != 1) {
            log("part '%s': its anchor is turned or scaled, baked light left out", part.name.c_str());
            continue;
        }
        placed.push_back({ part.source.light.get(), at, part.first_id });
        held.push_back(part.source.light);
    }
    return std::async(how, [placed = std::move(placed), held = std::move(held)] {
        return dailight::merge_lights(placed);
    });
}

// Pictures go to the GPU and are dropped here; the sources keep theirs.
void put_on(BakedLight light) {
    WornLight &baked = state().baked;
    release_charted();
    if (light.key) upload(light);
    else dai_render_baked_light(state().renderer, nullptr);
    light.irradiance = std::vector<uint32_t>();
    light.direction = std::vector<uint8_t>();
    for (dailight::LightGroup &group : light.groups) group.irradiance = std::vector<uint32_t>();
    baked.meshes.assign(light.meshes.size(), 0);
    baked.light = std::move(light);
}

// `source` with the second UV set; 0 when it is not the mesh that was baked.
dai_mesh charted_copy(const ChartedMesh &charts, dai_mesh source) {
    dai_renderer *r = state().renderer;
    std::vector<std::vector<dai_vertex>> vertices(charts.levels.size());
    std::vector<dai_mesh_lod_level> levels(charts.levels.size());
    for (uint32_t i = 0; i < levels.size(); ++i) {
        const ChartedMesh::Level &from = charts.levels[i];
        uint32_t vcount = 0, icount = 0;
        if (!dai_render_mesh_read(r, source, i, nullptr, &vcount, nullptr, &icount, &levels[i].screen_size)) return 0;
        std::vector<dai_vertex> plain(vcount);
        dai_render_mesh_read(r, source, i, plain.data(), &vcount, nullptr, nullptr, nullptr);
        vertices[i].reserve(from.source.size());
        for (size_t v = 0; v < from.source.size(); ++v) {
            if (from.source[v] >= vcount) return 0;
            vertices[i].push_back(plain[from.source[v]]);
            dai_vertex_set_light_uv(&vertices[i].back(), from.uv[v * 2], from.uv[v * 2 + 1]);
        }
        levels[i].vertices = vertices[i].data();
        levels[i].vertex_count = (uint32_t)vertices[i].size();
        levels[i].indices = from.idx.data();
        levels[i].index_count = (uint32_t)from.idx.size();
    }
    return levels.empty() ? 0 : dai_render_mesh_create_lods(r, levels.data(), (uint32_t)levels.size());
}

bool same_size(const dai_vec3 &a, const dai_vec3 &b) {
    const float LIMIT = 1e-3f;
    return std::fabs(a.x - b.x) < LIMIT && std::fabs(a.y - b.y) < LIMIT && std::fabs(a.z - b.z) < LIMIT;
}

// The lit version of one piece; an empty one when the scene has changed there.
// Where it stands is checked by the scene, frame by frame.
dai_lit_part dress(const LitPart &part, uint32_t index, const dai_render_instance &piece) {
    WornLight &baked = state().baked;
    if (!same_size(part.scale, piece.scale)) return dai_lit_part{};
    if (part.source_triangles != dai_render_mesh_tris(state().renderer, piece.mesh)) return dai_lit_part{};
    dai_mesh &mesh = baked.meshes[part.mesh];
    if (!mesh) mesh = charted_copy(baked.light.meshes[part.mesh], piece.mesh);
    if (!mesh) return dai_lit_part{};
    return dai_lit_part{ mesh, index + 1, part.position, part.rotation };
}

// Hands every node its lit pieces. Returns how many no longer fit.
size_t wear() {
    State &g = state();
    const std::vector<LitPart> &parts = g.baked.light.parts;
    std::vector<dai_render_instance> pieces(MAX_PIECES);
    size_t strangers = 0;
    for (size_t first = 0, next; first < parts.size(); first = next) {
        for (next = first; next < parts.size() && parts[next].node == parts[first].node;) ++next;
        const dai_entity e = dai_doc_sync_entity(g.sync, parts[first].node);
        const uint32_t count = e ? dai_scene_entity_instances(g.scene, e, pieces.data(), MAX_PIECES) : 0;
        std::vector<dai_lit_part> lit(count);
        for (size_t i = first; i < next; ++i) {
            if (parts[i].part < count) lit[parts[i].part] = dress(parts[i], (uint32_t)i, pieces[parts[i].part]);
            if (parts[i].part >= count || !lit[parts[i].part].light_map) ++strangers;
        }
        if (count) dai_scene_set_light(g.scene, e, lit.data(), count);
    }
    return strangers;
}

}  // namespace

void apply_baked_light(bool entities_changed) {
    State &g = state();
    WornLight &baked = g.baked;
    const std::string path = dailight::light_path(g.scene_path);
    const bool first = baked.path != path;
    if (first) {
        release_baked_light();
        baked.path = path;
        read_file(path, &baked.own);
    }
    // Merging takes some 10 ms, so it happens beside the picture a part comes or goes in
    // and is put on in the next one: fixed, so a film or a replay shows the same.
    bool recompose = first;
    if (baked.merging.valid()) {
        put_on(baked.merging.get());
        recompose = true;
    }
    if (first) {
        if (!g.run.parts.list.empty()) put_on(merge_of_the_parts(std::launch::deferred).get());
        else if (baked.own.key) put_on(std::move(baked.own));
    } else if (baked.parts_changed) {
        baked.merging = merge_of_the_parts(std::launch::async);
    }
    baked.parts_changed = false;
    baked.just_put_on = recompose;
    if (!baked.light.key || (!recompose && !entities_changed)) return;
    const size_t strangers = wear();
    if (recompose)
        log("baked light: %zu pieces, %zu changed since", baked.light.parts.size(), strangers);
}

void release_baked_light() {
    State &g = state();
    if (g.renderer) {
        release_charted();
        dai_render_baked_light(g.renderer, nullptr);
    }
    if (g.baked.merging.valid()) g.baked.merging.wait();
    g.baked = WornLight();
}

}  // namespace daigame

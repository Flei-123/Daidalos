#include "worn_meshes.hpp"

#include <algorithm>

namespace daigame {

void WornMeshes::wear(dai_renderer *r, int part, const dai_material_desc &look) {
    if (materials[part]) dai_render_material_update(r, materials[part], &look);
    else materials[part] = dai_render_material_create(r, &look);
}

void WornMeshes::release(dai_renderer *r) {
    for (int i = 0; i < PARTS; ++i) {
        if (meshes[i]) dai_render_mesh_destroy(r, meshes[i]);
        if (materials[i]) dai_render_material_destroy(r, materials[i]);
    }
    *this = WornMeshes();
}

WornMeshes take_worn(std::vector<WornMeshes> &old, dai_node node, const std::string &key, bool *made) {
    const auto known = std::find_if(old.begin(), old.end(),
                                    [&](const WornMeshes &w) { return w.node == node && w.key == key; });
    WornMeshes out;
    *made = known == old.end();
    if (*made) {
        out.node = node;
        out.key = key;
    } else {
        std::swap(out, *known);
    }
    return out;
}

uint32_t add_worn(const std::vector<WornMeshes> &all, std::vector<dai_render_instance> &instances, uint32_t count) {
    for (const WornMeshes &worn : all)
        for (int i = 0; i < WornMeshes::PARTS; ++i) {
            if (!worn.meshes[i] || count >= instances.size()) continue;
            dai_render_instance instance = dai_render_instance_default();
            instance.position = worn.position;
            instance.rotation = worn.rotation;
            instance.scale = { 1, 1, 1 };
            instance.color = { 1, 1, 1 };
            instance.mesh = worn.meshes[i];
            instance.material = worn.materials[i];
            instances[count++] = instance;
        }
    return count;
}

}  // namespace daigame

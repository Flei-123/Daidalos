#include "scene_names.hpp"

#include "game_state.hpp"
#include "parts/parts.hpp"

#include "dai_material.h"

#include <algorithm>

namespace daigame {
namespace {

void name_nodes(const dai_doc *doc, Named *named) {
    for (dai_node n : all_nodes(doc)) {
        const dai_node_desc *r = dai_doc_peek(doc, n);
        if (!r) continue;
        if (r->asset[0]) named->models.insert(asset_file(r->asset));
        const std::string list = r->materials;      // terrain layers and the like are further entries
        for (size_t at = 0, end; at < list.size(); at = end + 1) {
            end = std::min(list.find(';', at), list.size());
            const std::string one = list.substr(at, end - at);
            if (dai_matfile_is_file(one.c_str())) named->materials.insert(one);
        }
    }
}

}  // namespace

// Parts are loaded with their scene (warm_pipelines), so what they name counts as well.
Named named_by(const dai_doc *scene) {
    Named named;
    name_nodes(scene, &named);
    for (dai_node n : all_nodes(scene)) {
        const dai_node_desc *r = dai_doc_peek(scene, n);
        if (!r || !r->part[0]) continue;
        const PartSource source = read_part(r->part).get();
        if (source.doc) name_nodes(source.doc.get(), &named);
    }
    return named;
}

}  // namespace daigame

#include "game_faces.hpp"

#include "../../dai_vecmath.hpp"
#include "../game_state.hpp"
#include "../staging.hpp"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

// What a face looks at, in the space of its model. false: nothing, or it is not there.
bool looks_at(const char *name, const Stand &stand, dai_vec3 *out) {
    if (!name[0]) return false;
    dai_vec3 at = viewer_eye();
    if (std::strcmp(name, "camera") != 0) {
        const dai_node node = dai_doc_find(state().doc, name);
        if (!node) return false;
        // people meet each other's eyes, not the feet a figure stands on
        if (!joint_position(node, "eye_l", &at) && !live_transform(node, &at, nullptr)) return false;
    }
    const dai_vec3 way = daimath::rotate(daimath::conjugate(stand.rotation), daimath::difference(at, stand.position));
    *out = daimath::scaled(way, 1.0f / stand.scale);
    return true;
}

std::vector<dai_node> nodes_with_faces(ModelOf model_of) {
    const dai_doc *doc = state().doc;
    std::vector<dai_node> all(dai_doc_count(doc)), out;
    if (!all.empty()) dai_doc_nodes(doc, all.data(), (uint32_t)all.size());
    for (dai_node node : all) {
        const dai_node_desc *record = dai_doc_peek(doc, node);
        if (!record || !record->asset[0] || record->swarm) continue;
        const dai_node_desc &r = *record;
        const dai_model *model = model_of(r);
        if (model && daiface::has_face(model)) out.push_back(node);
    }
    return out;
}

// The faces of the scene, found again when the scene or the loaded models change.
const std::vector<dai_node> &faces_of_scene(ModelOf model_of) {
    State &g = state();
    const uint64_t revision = dai_doc_revision(g.doc);
    if (g.faces.doc != g.doc || g.faces.revision != revision || g.faces.models != g.models.size())
        g.faces = { g.doc, revision, g.models.size(), nodes_with_faces(model_of) };
    return g.faces.nodes;
}

void aim(daiface::Gaze *gaze, dai_node node, const dai_node_desc &r, const Stand &stand, double moment) {
    if (stand.scale <= 0) return;
    const auto found = state().run.gazes.find(node);
    if (found == state().run.gazes.end() || found->second.empty()) {       // no tick yet
        gaze->on = looks_at(r.face_look, stand, &gaze->at);
        return;
    }
    const std::vector<GazeChange> &track = found->second;
    for (size_t i = 0; i + 1 < track.size(); ++i) {
        daiface::PastGaze past;
        past.on = looks_at(track[i].target.c_str(), stand, &past.at);
        past.ago = (float)std::max(0.0, moment - track[i + 1].at);
        gaze->before.push_back(past);
    }
    gaze->on = looks_at(track.back().target.c_str(), stand, &gaze->at);
}

}  // namespace

void pose_faces(ModelOf model_of) {
    State &g = state();
    if (!g.doc) return;
    for (dai_node node : faces_of_scene(model_of))
        if (!g.poses.count(node)) g.poses[node].clip = -1;
}

void update_gazes(ModelOf model_of) {
    State &g = state();
    if (!g.doc) return;
    for (dai_node node : faces_of_scene(model_of)) {
        if (const dai_node_desc *r = dai_doc_peek(g.doc, node)) note_gaze(&g.run.gazes[node], r->face_look, land_seconds(0));
    }
}

std::vector<float> play_face(dai_node node, const dai_node_desc &r, dai_model *model, int clip, float seconds,
                             const Stand &stand, double moment, std::vector<float> *trs) {
    daiface::Order order;
    std::copy_n(r.face_channels, order.channels.size(), order.channels.begin());
    order.expression = r.face_expression;
    order.amount = r.face_amount;
    order.life = r.face_life;
    order.seed = r.face_seed ? (uint32_t)r.face_seed : (uint32_t)node;      // two people do not blink together
    aim(&order.gaze, node, r, stand, moment);
    order.gaze.attention = r.face_attention;
    return daiface::play_on(model, clip, seconds, order, moment, trs);
}

}  // namespace daigame

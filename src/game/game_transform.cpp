// Where an object really is: the body while simulated, the document otherwise.
#include "game_state.hpp"

namespace daigame {

dai_vec3 rotate(dai_quat q, dai_vec3 v) {
    float x = q.x, y = q.y, z = q.z, w = q.w;
    dai_vec3 u{ x, y, z };
    float uv = u.x * v.x + u.y * v.y + u.z * v.z;
    float uu = x * x + y * y + z * z;
    dai_vec3 c{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    return dai_vec3{ 2.0f * uv * u.x + (w * w - uu) * v.x + 2.0f * w * c.x,
                     2.0f * uv * u.y + (w * w - uu) * v.y + 2.0f * w * c.y,
                     2.0f * uv * u.z + (w * w - uu) * v.z + 2.0f * w * c.z };
}

// "Where is this really", the runtime's copy of dai_editor_live_transform's
// play branch: the body is the truth for anything simulated, the document for
// anything that is not (a camera, a marker, a pure graphics node).
int live_transform(dai_node n, dai_vec3 *pos, dai_quat *rot) {
    const dai_node_desc *rec = state().doc ? dai_doc_peek(state().doc, n) : nullptr;
    if (!rec) return 0;
    dai_vec3 wp{}, ws{ 1, 1, 1 };
    dai_quat wr{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, n, &wp, &wr, &ws);

    dai_entity ent = state().sync ? dai_doc_sync_entity(state().sync, n) : 0;
    if (ent && state().scene && dai_scene_follow_pose(state().scene, ent, pos, rot)) return 1;
    dai_body b = (ent && state().scene) ? dai_scene_body(state().scene, ent) : 0;
    dai_transform t{};
    if (!b || dai_body_get(state().world, b, &t) != DAI_OK) {
        if (pos) *pos = wp;
        if (rot) *rot = wr;
        return 1;
    }
    if (rot) *rot = t.rotation;
    if (pos) {
        *pos = t.position;
        // A collider centre offset puts the BODY somewhere the object is not.
        // Undone with the body's rotation, not the document's - the same fix
        // the editor needed.
        const dai_vec3 centre = rec->collider_center;
        if (centre.x || centre.y || centre.z) {
            dai_vec3 off = rotate(t.rotation, dai_vec3{ centre.x * ws.x, centre.y * ws.y, centre.z * ws.z });
            pos->x -= off.x; pos->y -= off.y; pos->z -= off.z;
        }
    }
    return 1;
}

// The whole pose, also the part that was not given: the document still holds
// the place where the run began, and the next sync puts the body wherever the
// document says. Turning alone would throw a walking figure back to its start.
static void write_live_pose(dai_node n, const dai_vec3 *pos, const dai_quat *rot) {
    dai_vec3 place{};
    dai_quat turn{ 0, 0, 0, 1 };
    if (!live_transform(n, &place, &turn)) return;
    dai_doc_begin(state().doc, "script");
    dai_doc_set_world_position(state().doc, n, pos ? *pos : place);
    dai_doc_set_world_rotation(state().doc, n, rot ? *rot : turn);
    dai_doc_commit(state().doc);
}

void live_set_transform(dai_node n, const dai_vec3 *pos, const dai_quat *rot) {
    if (!state().doc || (!pos && !rot)) return;
    dai_entity ent = state().sync ? dai_doc_sync_entity(state().sync, n) : 0;
    dai_body b = (ent && state().scene) ? dai_scene_body(state().scene, ent) : 0;
    if (!b) {
        // Nothing simulates it: the document is where it lives. This is how a
        // script moves a camera.
        dai_node_desc rec{};
        if (dai_doc_get(state().doc, n, &rec) != DAI_OK) return;
        dai_doc_begin(state().doc, "script");
        if (pos) rec.position = *pos;
        if (rot) rec.rotation = *rot;
        dai_doc_set(state().doc, n, &rec);
        dai_doc_commit(state().doc);
        return;
    }
    // In a hierarchy the body alone is not enough: the children of a pivot would
    // stay where they were, and a child would jump back to its authored place
    // the next time its parent moves. The document is the only place the
    // hierarchy is resolved from, so such a node goes there as well.
    dai_node kids[1];
    dai_node_desc placed{};
    const bool child = dai_doc_get(state().doc, n, &placed) == DAI_OK && placed.parent != DAI_INVALID_NODE;
    if (child || dai_doc_children(state().doc, n, kids, 1) > 0) write_live_pose(n, pos, rot);
    dai_transform t{};
    if (dai_body_get(state().world, b, &t) != DAI_OK) return;
    if (rot) t.rotation = *rot;
    if (pos) {
        dai_node_desc rec{};
        dai_vec3 wp{}, ws{ 1, 1, 1 };
        dai_quat wrq{ 0, 0, 0, 1 };
        dai_doc_world_transform(state().doc, n, &wp, &wrq, &ws);
        t.position = *pos;
        if (dai_doc_get(state().doc, n, &rec) == DAI_OK &&
            (rec.collider_center.x || rec.collider_center.y || rec.collider_center.z)) {
            dai_vec3 off = rotate(t.rotation, dai_vec3{ rec.collider_center.x * ws.x,
                                                      rec.collider_center.y * ws.y,
                                                      rec.collider_center.z * ws.z });
            t.position.x += off.x; t.position.y += off.y; t.position.z += off.z;
        }
    }
    dai_body_set_transform(state().world, b, t.position, t.rotation);
}

void bodies_under(dai_node node, std::vector<dai_body> *out) {
    const State &g = state();
    const dai_entity entity = g.sync ? dai_doc_sync_entity(g.sync, node) : 0;
    const dai_body body = entity ? dai_scene_body(g.scene, entity) : 0;
    if (body) out->push_back(body);
    const uint32_t count = dai_doc_children(g.doc, node, nullptr, 0);
    std::vector<dai_node> children(count);
    if (count) dai_doc_children(g.doc, node, children.data(), count);
    for (dai_node child : children) bodies_under(child, out);
}

}  // namespace daigame

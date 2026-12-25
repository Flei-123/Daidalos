#include "far_card.hpp"

#include "card_drawing.hpp"
#include "dai_baked_light.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dailand {
namespace {

// Below a half: smaller levels of the picture average thin twigs with nothing,
// and a forest must not thin out with distance.
const float CUT = 0.35f;
// The picture from above lies where a crown is still wide.
const float ABOVE_AT = 0.3f;            // of the height
const float ROUGHNESS = 0.9f;

dai_vec3 turned(const dai_quat &q, const dai_vec3 &v) {
    const dai_vec3 t{ 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x) };
    return dai_vec3{ v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
                     v.z + q.w * t.z + q.x * t.y - q.y * t.x };
}

Skin skin_of(dai_renderer *r, dai_material material) {
    Skin skin;
    dai_material_surface surface{};
    if (dai_render_material_surface(r, material, &surface) != DAI_OK) return skin;
    skin.cutout = surface.cutout != 0;
    skin.picture.resize((size_t)SKIN_PICTURE * SKIN_PICTURE * 4);
    skin.color = surface.color;
    if (dai_render_material_picture(r, material, SKIN_PICTURE, skin.picture.data()) == DAI_OK) return skin;
    skin.picture.clear();
    skin.color = surface.albedo;
    return skin;
}

struct Piece {
    std::vector<Corner> corners;
    std::vector<uint32_t> indices;
    Skin skin;
};

bool read_piece(dai_renderer *r, const dai_render_part &part, Piece *out) {
    uint32_t vertices = 0, indices = 0;
    if (!dai_render_mesh_read(r, part.mesh, 0, nullptr, &vertices, nullptr, &indices, nullptr)) return false;
    std::vector<dai_vertex> plain(vertices);
    out->indices.resize(indices);
    dai_render_mesh_read(r, part.mesh, 0, plain.data(), &vertices, out->indices.data(), &indices, nullptr);
    for (const dai_vertex &v : plain) {
        const dai_vec3 scaled{ v.position.x * part.scale.x, v.position.y * part.scale.y, v.position.z * part.scale.z };
        const dai_vec3 p = turned(part.rotation, scaled);
        out->corners.push_back({ { p.x + part.position.x, p.y + part.position.y, p.z + part.position.z },
                                 turned(part.rotation, v.normal), v.u, v.v });
    }
    out->skin = skin_of(r, part.material);
    return true;
}

Reach reach_of(const std::vector<Piece> &pieces) {
    Reach reach;
    for (const Piece &piece : pieces)
        for (const Corner &c : piece.corners) {
            reach.low = std::min(reach.low, c.position.y);
            reach.high = std::max(reach.high, c.position.y);
            reach.wide = std::max({ reach.wide, std::fabs(c.position.x), std::fabs(c.position.z) });
        }
    return reach;
}

struct CardMesh {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;

    void quad(View view, const dai_vec3 corners[4], const dai_vec3 &normal, bool mirrored = false) {
        const uint32_t base = (uint32_t)vertices.size();
        static const float U[4] = { 0, 1, 1, 0 }, V[4] = { 1, 1, 0, 0 };
        for (int i = 0; i < 4; ++i) {
            dai_vertex v{};
            v.position = corners[i];
            v.normal = normal;
            const float u = mirrored ? 1 - U[i] : U[i];
            v.u = ((float)view + 0.5f / PICTURE + u * (1 - 1.0f / PICTURE)) / (float)VIEWS;
            v.v = V[i];
            vertices.push_back(v);
        }
        for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) indices.push_back(base + i);
    }

    explicit CardMesh(const Reach &r) {
        const float w = r.wide, lo = r.low, hi = r.high, at = lo + ABOVE_AT * r.height();
        const dai_vec3 front[4] = { { -w, lo, 0 }, { w, lo, 0 }, { w, hi, 0 }, { -w, hi, 0 } };
        const dai_vec3 back[4] = { front[1], front[0], front[3], front[2] };
        const dai_vec3 right[4] = { { 0, lo, w }, { 0, lo, -w }, { 0, hi, -w }, { 0, hi, w } };
        const dai_vec3 left[4] = { right[1], right[0], right[3], right[2] };
        const dai_vec3 top[4] = { { -w, at, w }, { w, at, w }, { w, at, -w }, { -w, at, -w } };
        quad(FRONT, front, { 0, 0, 1 });
        quad(FRONT, back, { 0, 0, -1 }, true);
        quad(SIDE, right, { 1, 0, 0 });
        quad(SIDE, left, { -1, 0, 0 }, true);
        quad(ABOVE, top, { 0, 1, 0 });
    }
};

bool upload(dai_renderer *r, const Reach &reach, const std::vector<uint8_t> &color, const std::vector<uint8_t> &normal,
            FarCard *out) {
    const CardMesh card(reach);
    out->picture = dai_render_texture_create(r, color.data(), PICTURE * VIEWS, PICTURE, DAI_TEXTURE_COLOR_MAP);
    out->normals = dai_render_texture_create(r, normal.data(), PICTURE * VIEWS, PICTURE, DAI_TEXTURE_NORMAL_MAP);
    dai_material_desc look = dai_material_desc_default();
    look.base_color_tex = out->picture;
    look.normal_tex = out->normals;
    look.normal_strength = 1;
    look.alpha_cutoff = CUT;
    look.roughness = ROUGHNESS;
    look.name = "far card";
    out->material = dai_render_material_create(r, &look);
    out->mesh = dai_render_mesh_create(r, card.vertices.data(), (uint32_t)card.vertices.size(), card.indices.data(),
                                       (uint32_t)card.indices.size());
    if (out->picture && out->normals && out->material && out->mesh) return true;
    release_far_card(r, out);
    return false;
}

}  // namespace

dai_render_part FarCard::part() const {
    return dai_render_part{ mesh, material, { 0, 0, 0 }, { 0, 0, 0, 1 }, { 1, 1, 1 } };
}

bool make_far_card(dai_renderer *r, const dai_render_part *parts, uint32_t count, FarCard *out) {
    std::vector<Piece> pieces;
    for (uint32_t i = 0; i < count; ++i) {
        Piece piece;
        if (read_piece(r, parts[i], &piece)) pieces.push_back(std::move(piece));
    }
    const Reach reach = reach_of(pieces);
    if (pieces.empty() || !(reach.height() > 0) || !(reach.wide > 0)) return false;
    CardDrawing drawing(reach);
    for (const Piece &piece : pieces)
        for (size_t i = 0; i + 2 < piece.indices.size(); i += 3) {
            const Corner corners[3] = { piece.corners[piece.indices[i]], piece.corners[piece.indices[i + 1]],
                                        piece.corners[piece.indices[i + 2]] };
            drawing.triangle(corners, piece.skin);
        }
    std::vector<uint8_t> color, normal;
    return drawing.finish(&color, &normal) && upload(r, reach, color, normal, out);
}

void release_far_card(dai_renderer *r, FarCard *card) {
    if (card->mesh) dai_render_mesh_destroy(r, card->mesh);
    if (card->material) dai_render_material_destroy(r, card->material);
    if (card->picture) dai_render_texture_destroy(r, card->picture);
    if (card->normals) dai_render_texture_destroy(r, card->normals);
    *card = FarCard();
}

}  // namespace dailand

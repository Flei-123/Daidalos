#include "far_card.hpp"

#include "card_drawing.hpp"
#include "dai_baked_light.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dailand {
namespace {

const float CUT = 0.5f;
// The picture from above lies where a crown is still wide.
const float ABOVE_AT = 0.3f;            // of the height
const float ROUGHNESS = 0.9f;
const uint32_t CASTER_SIDES = 8;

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
    skin.translucency = surface.translucency;
    skin.picture.resize((size_t)SKIN_PICTURE * SKIN_PICTURE * 4);
    skin.color = surface.color;
    if (dai_render_material_picture(r, material, SKIN_PICTURE, skin.picture.data()) == DAI_OK) return skin;
    skin.picture.clear();
    skin.color = surface.albedo;
    return skin;
}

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

// Corners from the lower left one, against the clock.
dai_mesh make_card(dai_renderer *r, View view, const dai_vec3 corners[4], const dai_vec3 &normal) {
    static const float U[4] = { 0, 1, 1, 0 }, V[4] = { 1, 1, 0, 0 };
    dai_vertex vertices[4] = {};
    for (int i = 0; i < 4; ++i) {
        vertices[i].position = corners[i];
        vertices[i].normal = normal;
        vertices[i].u = ((float)view + 0.5f / PICTURE + U[i] * (1 - 1.0f / PICTURE)) / (float)VIEWS;
        vertices[i].v = V[i];
    }
    const uint32_t indices[6] = { 0, 1, 2, 0, 2, 3 };
    return dai_render_mesh_create(r, vertices, 4, indices, 6);
}

void make_cards(dai_renderer *r, const Reach &reach, FarCard *out) {
    const float w = reach.wide, lo = reach.low, hi = reach.high, at = lo + ABOVE_AT * reach.height();
    const dai_vec3 standing[4] = { { -w, lo, 0 }, { w, lo, 0 }, { w, hi, 0 }, { -w, hi, 0 } };
    const dai_vec3 lying[4] = { { -w, at, w }, { w, at, w }, { w, at, -w }, { -w, at, -w } };
    out->side.mesh = make_card(r, 0, standing, { 0, 0, 1 });
    out->top.mesh = make_card(r, ABOVE, lying, { 0, 1, 0 });
}

// The slices as rings joined to one closed solid. Up its height v runs over the picture
// of upload_shares(), bottom first.
dai_mesh make_caster(dai_renderer *r, const Reach &reach, const Slice slices[SLICES]) {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
    // seen from all around, a polygon is narrower than the circle its corners lie on
    const float corner = 3.1415927f / (float)CASTER_SIDES, wider = corner / std::sin(corner);
    const auto point = [&](float x, float y, float z) {
        dai_vertex v{};
        v.position = dai_vec3{ x, y, z };
        v.normal = dai_vec3{ 0, 1, 0 };
        v.u = 0.5f;
        v.v = std::min(std::max((y - reach.low) / reach.height(), 0.5f / SLICES), 1 - 0.5f / SLICES);
        vertices.push_back(v);
    };
    point(slices[0].x, reach.low, slices[0].z);
    for (uint32_t i = 0; i < SLICES; ++i)
        for (uint32_t s = 0; s < CASTER_SIDES; ++s) {
            const float turn = 2 * corner * (float)s, radius = slices[i].radius * wider;
            point(slices[i].x + radius * std::cos(turn), reach.low + ((float)i + 0.5f) / SLICES * reach.height(),
                  slices[i].z - radius * std::sin(turn));
        }
    point(slices[SLICES - 1].x, reach.high, slices[SLICES - 1].z);
    const uint32_t top = (uint32_t)vertices.size() - 1;
    const auto ring = [](uint32_t i, uint32_t s) { return 1 + i * CASTER_SIDES + s % CASTER_SIDES; };
    for (uint32_t s = 0; s < CASTER_SIDES; ++s) {
        indices.insert(indices.end(), { 0, ring(0, s + 1), ring(0, s), top, ring(SLICES - 1, s), ring(SLICES - 1, s + 1) });
        for (uint32_t i = 0; i + 1 < SLICES; ++i)
            indices.insert(indices.end(), { ring(i, s), ring(i, s + 1), ring(i + 1, s + 1), ring(i, s), ring(i + 1, s + 1), ring(i + 1, s) });
    }
    return dai_render_mesh_create(r, vertices.data(), (uint32_t)vertices.size(), indices.data(), (uint32_t)indices.size());
}

// So far away the holes of a crown are smaller than what the shadow map can hold: the
// solid throws the share of a shadow that the model fills of its outline.
void make_shadow(dai_renderer *r, const Reach &reach, const Slice slices[SLICES], FarCard *out) {
    uint8_t shares[SLICES * 4];
    for (uint32_t i = 0; i < SLICES; ++i) {
        std::fill_n(shares + i * 4, 3, (uint8_t)255);
        shares[i * 4 + 3] = (uint8_t)std::lround(255 * slices[i].share);
    }
    out->shares = dai_render_texture_create(r, shares, 1, SLICES, DAI_TEXTURE_VALUES);
    dai_material_desc look = dai_material_desc_default();
    look.base_color_tex = out->shares;
    look.foliage = LEAST_STRAY;
    look.name = "far shadow";
    out->shadow.material = dai_render_material_create(r, &look);
    out->shadow.mesh = make_caster(r, reach, slices);
}

bool upload(dai_renderer *r, const Reach &reach, const std::vector<uint8_t> &color, const std::vector<uint8_t> &normal,
            float stray, float translucency, FarCard *out) {
    out->picture = dai_render_texture_create(r, color.data(), PICTURE * VIEWS, PICTURE, DAI_TEXTURE_FOLIAGE_MAP);
    out->normals = dai_render_texture_create(r, normal.data(), PICTURE * VIEWS, PICTURE, DAI_TEXTURE_NORMAL_MAP);
    dai_material_desc look = dai_material_desc_default();
    look.base_color_tex = out->picture;
    look.normal_tex = out->normals;
    look.normal_strength = 1;
    look.alpha_cutoff = CUT;            // for rays, which know no shares
    look.foliage = stray;
    look.translucency = translucency;
    look.roughness = ROUGHNESS;
    look.name = "far card";
    out->side.material = out->top.material = dai_render_material_create(r, &look);
    make_cards(r, reach, out);
    if (out->picture && out->normals && out->side.material && out->side.mesh && out->top.mesh && out->shadow.mesh &&
        out->shares && out->shadow.material) return true;
    release_far_card(r, out);
    return false;
}

}  // namespace

void FarCard::describe(dai_scatter_desc *out) const {
    if (!side.mesh) return;
    out->far_part = &side;
    out->far_views = SIDES;
    out->far_top = &top;
    out->far_caster = &shadow;
}

bool make_far_card(dai_renderer *r, const dai_render_part *parts, uint32_t count, FarCard *out,
                   const std::function<void(const std::function<void()> &)> &run) {
    std::vector<Piece> pieces;
    for (uint32_t i = 0; i < count; ++i) {
        Piece piece;
        if (read_piece(r, parts[i], &piece)) pieces.push_back(std::move(piece));
        dai_render_loading_step(r);
    }
    const Reach reach = reach_of(pieces);
    if (pieces.empty() || !(reach.height() > 0) || !(reach.wide > 0)) return false;
    float translucency = 0;             // of the leaves: hardly any wood is seen from afar
    for (const Piece &piece : pieces) translucency = std::max(translucency, piece.skin.translucency);
    std::vector<uint8_t> color, normal;
    Slice slices[SLICES];
    bool drawn = false;
    float stray = 0;
    const auto draw = [&] {
        // Made here: clearing its samples (66 MB) took a picture's time on the render thread.
        CardDrawing drawing(reach);
        drawing.draw(pieces);
        drawing.slices(slices);
        stray = drawing.stray();
        drawn = drawing.finish(&color, &normal);
    };
    if (run) run(draw);
    else draw();
    out->side = out->top = out->shadow = dai_render_part{ 0, 0, { 0, 0, 0 }, { 0, 0, 0, 1 }, { 1, 1, 1 } };
    make_shadow(r, reach, slices, out);
    dai_render_loading_step(r);
    return drawn && upload(r, reach, color, normal, stray, translucency, out);
}

void release_far_card(dai_renderer *r, FarCard *card) {
    for (const dai_render_part *part : { &card->side, &card->top, &card->shadow })
        if (part->mesh) dai_render_mesh_destroy(r, part->mesh);
    for (const dai_material material : { card->side.material, card->shadow.material })
        if (material) dai_render_material_destroy(r, material);
    for (const dai_texture picture : { card->picture, card->normals, card->shares })
        if (picture) dai_render_texture_destroy(r, picture);
    *card = FarCard();
}

}  // namespace dailand

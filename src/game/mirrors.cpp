#include "mirrors.hpp"

#include "dai_vecmath.hpp"
#include "screen_views.hpp"
#include "staging.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

using namespace daimath;

const float DEGREES = 180.0f / 3.14159265f;
const float SAME_WAY = 0.999f;              // of two normals on one flat side
const float TIE = 0.01f;                    // a pane has a back as large as its front
const float CLOSEST = 0.02f;                // metres of the eye to the glass, or the view opens to 180 degrees
const float GLASS = 0.002f;                 // metres in front of it that are not mirrored, or it mirrors itself
const int WIDEST = 4096;

// A mesh of the glass, its corners in the space of the model.
struct Sheet {
    dai_render_part *part;
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<dai_vec3> points;

    dai_vec3 triangle(size_t i) const {      // its normal, as long as twice its area
        const dai_vec3 &a = points[indices[i]];
        return cross(difference(points[indices[i + 1]], a), difference(points[indices[i + 2]], a));
    }
};

std::vector<Sheet> read_sheets(const std::vector<dai_render_part *> &parts) {
    std::vector<Sheet> sheets;
    for (dai_render_part *part : parts) {
        Sheet sheet{ part, {}, {}, {} };
        if (!read_part(*part, &sheet.vertices, &sheet.indices)) continue;
        for (const dai_vertex &v : sheet.vertices) sheet.points.push_back(point_of_part(*part, v.position));
        sheets.push_back(std::move(sheet));
    }
    return sheets;
}

dai_vec3 find_front(const std::vector<Sheet> &sheets) {
    struct Side { dai_vec3 way; float area; };
    std::vector<Side> sides;
    for (const Sheet &sheet : sheets)
        for (size_t i = 0; i + 2 < sheet.indices.size(); i += 3) {
            const dai_vec3 n = sheet.triangle(i), way = unit(n);
            const auto same = std::find_if(sides.begin(), sides.end(), [&](const Side &s) { return dot(s.way, way) > SAME_WAY; });
            if (same == sides.end()) sides.push_back({ way, length(n) });
            else same->area += length(n);
        }
    const auto worth = [](const Side &s) { return s.area * (1 + TIE * s.way.z); };
    const auto best = std::max_element(sides.begin(), sides.end(), [&](const Side &a, const Side &b) { return worth(a) < worth(b); });
    return best == sides.end() ? dai_vec3{} : best->way;
}

// From corner to corner of what faces the front.
void span_pane(const std::vector<Sheet> &sheets, MirrorPane *pane) {
    const dai_vec3 axes[3] = { pane->right, pane->up, pane->front };
    float lowest[3] = { 1e9f, 1e9f, 1e9f }, highest[3] = { -1e9f, -1e9f, -1e9f };
    for (const Sheet &sheet : sheets)
        for (size_t i = 0; i + 2 < sheet.indices.size(); i += 3) {
            if (dot(unit(sheet.triangle(i)), pane->front) < SAME_WAY) continue;
            for (size_t corner = i; corner < i + 3; ++corner)
                for (int a = 0; a < 3; ++a) {
                    const float at = dot(sheet.points[sheet.indices[corner]], axes[a]);
                    lowest[a] = std::min(lowest[a], at);
                    highest[a] = std::max(highest[a], at);
                }
        }
    pane->half_width = (highest[0] - lowest[0]) * 0.5f;
    pane->half_height = (highest[1] - lowest[1]) * 0.5f;
    pane->middle = sum(sum(scaled(axes[0], (highest[0] + lowest[0]) * 0.5f), scaled(axes[1], (highest[1] + lowest[1]) * 0.5f)),
                       scaled(axes[2], highest[2]));
}

// The picture is taken from behind the glass, so its left is on the right of who looks in.
void lay_picture(const MirrorPane &pane, Sheet *sheet) {
    for (size_t i = 0; i < sheet->vertices.size(); ++i) {
        const dai_vec3 off = difference(sheet->points[i], pane.middle);
        sheet->vertices[i].u = 0.5f - dot(off, pane.right) / (2 * pane.half_width);
        sheet->vertices[i].v = 0.5f - dot(off, pane.up) / (2 * pane.half_height);
    }
}

}  // namespace

bool lay_mirror(const std::vector<dai_render_part *> &parts, MirrorPane *pane, std::vector<dai_mesh> *made) {
    std::vector<Sheet> sheets = read_sheets(parts);
    pane->front = find_front(sheets);
    if (is_zero(pane->front)) return false;
    const bool lies = std::fabs(pane->front.y) > SAME_WAY;
    pane->right = unit(cross(lies ? dai_vec3{ 0, 0, -1 } : dai_vec3{ 0, 1, 0 }, pane->front));
    pane->up = cross(pane->front, pane->right);
    span_pane(sheets, pane);
    if (pane->half_width <= 0 || pane->half_height <= 0) return false;
    for (Sheet &sheet : sheets) {
        lay_picture(*pane, &sheet);
        const dai_mesh mesh = dai_render_mesh_create(state().renderer, sheet.vertices.data(), (uint32_t)sheet.vertices.size(),
                                                     sheet.indices.data(), (uint32_t)sheet.indices.size());
        if (!mesh) continue;
        sheet.part->mesh = mesh;
        made->push_back(mesh);
    }
    return true;
}

MirrorPane pane_in_world(dai_node node, const MirrorPane &pane) {
    MirrorPane out;
    if (is_zero(pane.front)) {
        NodeBox box;
        if (!node_box(node, &box)) return out;
        out.right = rotate(box.rotation, dai_vec3{ 1, 0, 0 });
        out.up = rotate(box.rotation, dai_vec3{ 0, 1, 0 });
        out.front = rotate(box.rotation, dai_vec3{ 0, 0, 1 });
        out.half_width = box.half.x;
        out.half_height = box.half.y;
        out.middle = sum(box.centre, scaled(out.front, box.half.z));
        return out;
    }
    dai_vec3 at{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &at, &turn, &scale);
    live_transform(node, &at, &turn);
    out.right = rotate(turn, pane.right);
    out.up = rotate(turn, pane.up);
    out.front = rotate(turn, pane.front);
    out.half_width = pane.half_width * length(mul(pane.right, scale));
    out.half_height = pane.half_height * length(mul(pane.up, scale));
    out.middle = sum(at, rotate(turn, mul(pane.middle, scale)));
    return out;
}

uint32_t mirror_width(const MirrorPane &pane, uint32_t height) {
    if (pane.half_height <= 0) return height;
    return (uint32_t)std::min(std::max((int)std::lround((float)height * pane.half_width / pane.half_height), 1), WIDEST);
}

// The mirrored eye looks straight out of the wall; the lens is shifted until its picture
// is the pane. The glass is the near plane, so nothing behind it gets in.
bool mirror_view(const MirrorPane &pane, const Camera &camera, uint32_t height, ScreenView *out) {
    const float before = dot(difference(camera.eye, pane.middle), pane.front);
    if (before <= 0 || pane.half_width <= 0 || pane.half_height <= 0) return false;
    const float distance = std::max(before, CLOSEST);
    Camera &mirrored = out->camera;
    mirrored.eye = difference(camera.eye, scaled(pane.front, before + distance));
    mirrored.look = sum(mirrored.eye, pane.front);
    mirrored.fov = 2 * std::atan(pane.half_height / distance) * DEGREES;
    mirrored.near_plane = distance + GLASS;
    mirrored.far_plane = std::max(camera.far_plane, 2 * mirrored.near_plane);
    const dai_vec3 to = difference(pane.middle, mirrored.eye);
    mirrored.shift = dot(to, pane.up) / pane.half_height;

    dai_side_view &v = out->view;
    v.width = mirror_width(pane, height);
    v.height = height;
    v.scene = 1;
    v.eye = mirrored.eye;
    v.target = mirrored.look;
    v.up = pane.up;
    v.fov = mirrored.fov;
    v.nearest = mirrored.near_plane;
    v.farthest = mirrored.far_plane;
    v.shift = mirrored.shift;
    v.shift_right = -dot(to, pane.right) / pane.half_width;
    return true;
}

}  // namespace daigame

// Scattered copies: cells to cull many at once, then a level per copy.

#include "rhi_vulkan_scatter.hpp"
#include "rhi_vulkan_lod.hpp"

#include "dai_scatter.h"

#include <algorithm>
#include <cstdio>

namespace {

const uint32_t PLACES_PER_CELL = 96;
// Copies change to a coarser level within this share of the distance around it.
const float SPREAD = 0.3f;
// What the water shows counts as that much farther away.
const float MIRROR_COARSER = 2.0f;
// The far part takes over below this share of the picture's height.
const float FAR_SCREEN = 0.14f;
// The eye stands between two views of the far part: this share of the way from one to
// the next both are drawn.
const float VIEW_FADE = 0.35f;
// Sine of the height of the eye from which the far part is drawn from above as well.
const float TOP_FROM = 0.04f, TOP_FULL = 0.14f;
// A sun straight above would push the caster below the ground.
const float LOWEST_SUN_SHIFT = 0.4f;

struct Cell {
    dai_vec3 middle;
    float    radius;                // around everything that stands in it
    uint32_t first, count;
};

struct Count {
    uint32_t seen = 0, distant = 0;
};

struct Scatter {
    std::vector<dai_scatter_place> places;      // cell by cell
    std::vector<Cell> cells;
    std::vector<dai_render_part> parts;         // of the model, then those below
    size_t near_parts = 0;
    size_t far_part = 0, far_top = 0, far_caster = 0;   // in `parts`, 0 = there is none
    uint32_t far_views = 0;
    float far_distance = 0;
    float radius = 0;               // of the model at scale 1, around its origin
    float wide = 0;                 // likewise, from its axis sideways
    uint32_t version = 0;           // tells two scatters in the same slot apart
    // Far away the picture is the far part, the shadow that of the model. The
    // far part stands in the middle of the model and would lie in its shadow,
    // so it casts from as far behind it as it is wide: along the ray,
    // where the shadow on the ground stays the same.
    dai_vec3 shadow_shift(const float sun[3]) const {
        const float sideways = fmaxf(sqrtf(sun[0] * sun[0] + sun[2] * sun[2]), LOWEST_SUN_SHIFT);
        const float by = -wide / sideways;
        return dai_vec3{ sun[0] * by, sun[1] * by, sun[2] * by };
    }
};

} // namespace

struct dai_scatters {
    std::vector<Scatter> slots;                 // a handle is the slot + 1
    uint32_t versions = 0;
    Count seen;                                 // by the last frame's camera
};

namespace {

// Between 0 and 1, the same for a place in every frame.
float chance(const dai_scatter_place &p) {
    const uint32_t bits[2] = { (uint32_t)(int32_t)(p.position.x * 64.0f), (uint32_t)(int32_t)(p.position.z * 64.0f) };
    uint32_t h = bits[0] * 0x9E3779B1u ^ bits[1] * 0x85EBCA77u;
    h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
    return (float)((h ^ (h >> 13)) & 0xFFFFu) / 65535.0f;
}

float length(const dai_vec3 &v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }

float width_of(const dai_scatter_place &p) { return p.width > 0.0f ? p.width : 1.0f; }
// Of a sphere around the copy, for a model of radius 1.
float reach_of(const dai_scatter_place &p) { return fabsf(p.scale) * fmaxf(width_of(p), 1.0f); }

// First the turn around the trunk, then the lean.
dai_quat turned(const dai_scatter_place &p, const dai_quat &q) {
    const float s = sinf(p.yaw * 0.5f), c = cosf(p.yaw * 0.5f);     // (0, s, 0, c) * q
    const dai_quat t{ c * q.x + s * q.z, c * q.y + s * q.w, c * q.z - s * q.x, c * q.w - s * q.y };
    const float lean = sqrtf(p.lean_x * p.lean_x + p.lean_z * p.lean_z);
    if (lean == 0.0f) return t;
    const float a = sinf(lean * 0.5f) * p.lean_z / lean, b = -sinf(lean * 0.5f) * p.lean_x / lean, w = cosf(lean * 0.5f);
    return dai_quat{ a * t.w - b * t.y + w * t.x, b * t.x - a * t.z + w * t.y,      // (a, 0, b, w) * t
                     a * t.y + b * t.w + w * t.z, w * t.w - a * t.x - b * t.z };
}

dai_vec3 placed(const dai_scatter_place &p, const dai_vec3 &v) {
    const float wide = p.scale * width_of(p);
    const dai_vec3 u{ v.x * wide, v.y * p.scale, v.z * wide };
    const dai_quat q = turned(p, { 0, 0, 0, 1 });
    const dai_vec3 t{ 2 * (q.y * u.z - q.z * u.y), 2 * (q.z * u.x - q.x * u.z), 2 * (q.x * u.y - q.y * u.x) };
    return dai_vec3{ p.position.x + u.x + q.w * t.x + q.y * t.z - q.z * t.y, p.position.y + u.y + q.w * t.y + q.z * t.x - q.x * t.z,
                     p.position.z + u.z + q.w * t.z + q.x * t.y - q.y * t.x };
}

dai_render_instance instance_of(const dai_renderer *r, const dai_scatter_place &p, const dai_render_part &part,
                                uint32_t mesh) {
    dai_render_instance in = dai_render_instance_default();
    in.position = placed(p, part.position);
    in.rotation = turned(p, part.rotation);
    const float wide = p.scale * width_of(p);
    in.scale = dai_vec3{ part.scale.x * wide, part.scale.y * p.scale, part.scale.z * wide };
    in.color = dai_vec3{ p.tint, p.tint, p.tint };
    in.mesh = mesh;
    in.material = part.material < r->materials.size() ? part.material : 0;
    return in;
}

float part_width(const dai_renderer *r, const dai_render_part &part) {
    const MeshEntry &e = r->meshes[part.mesh < r->meshes.size() ? part.mesh : (uint32_t)DAI_MESH_BOX];
    return fmaxf(fabsf(part.position.x) + e.extent[0] * fabsf(part.scale.x),
                 fabsf(part.position.z) + e.extent[2] * fabsf(part.scale.z));
}

float part_radius(const dai_renderer *r, const dai_render_part &part) {
    dai_render_instance in = dai_render_instance_default();
    in.mesh = part.mesh;
    in.scale = part.scale;
    return length(part.position) + vk_instance_radius(r, in);
}

Cell cell_around(const std::vector<dai_scatter_place> &places, uint32_t first, uint32_t count, float model_radius) {
    dai_vec3 lo = places[first].position, hi = lo;
    float largest = 0;
    for (uint32_t i = first; i < first + count; ++i) {
        const dai_vec3 &p = places[i].position;
        lo = { fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z) };
        hi = { fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z) };
        largest = fmaxf(largest, reach_of(places[i]));
    }
    const dai_vec3 half{ (hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f };
    return { { lo.x + half.x, lo.y + half.y, lo.z + half.z }, length(half) + largest * model_radius, first, count };
}

// Sorts the places into squares of the ground and puts a sphere around each.
void build_cells(Scatter *s) {
    std::vector<dai_scatter_place> &places = s->places;
    dai_vec3 lo = places[0].position, hi = lo;
    for (const dai_scatter_place &p : places) {
        lo.x = fminf(lo.x, p.position.x); hi.x = fmaxf(hi.x, p.position.x);
        lo.z = fminf(lo.z, p.position.z); hi.z = fmaxf(hi.z, p.position.z);
    }
    const float side = fmaxf(fmaxf(hi.x - lo.x, hi.z - lo.z), 1e-3f);
    const float per_side = ceilf(sqrtf((float)places.size() / (float)PLACES_PER_CELL));
    const auto cell_of = [&](const dai_scatter_place &p) {
        const uint32_t x = (uint32_t)((p.position.x - lo.x) / side * per_side * 0.9999f);
        const uint32_t z = (uint32_t)((p.position.z - lo.z) / side * per_side * 0.9999f);
        return z * (uint32_t)per_side + x;
    };
    std::stable_sort(places.begin(), places.end(), [&](const dai_scatter_place &a, const dai_scatter_place &b) {
        return cell_of(a) < cell_of(b);
    });
    for (uint32_t first = 0, i = 1; i <= places.size(); ++i) {
        if (i < places.size() && cell_of(places[i]) == cell_of(places[first])) continue;
        s->cells.push_back(cell_around(places, first, i - first, s->radius));
        first = i;
    }
}

// What the copies of one scatter are drawn as, collected batch by batch.
class Picker {
public:
    Picker(const dai_renderer *r, const Scatter &s, uint32_t slot, ScatterView view, const LodRule &rule)
        : r_(r), scatter_(s), rule_(rule), view_(view) {
        for (size_t p = 0; p < s.parts.size(); ++p) {
            first_batch_.push_back((uint32_t)batches_.size());
            const MeshEntry &e = r->meshes[mesh_of(p)];
            add_batches(slot, p, mesh_of(p), false);
            radius_.push_back(mesh_radius(p));
            for (uint32_t i = 0; i < e.lod_count; ++i) add_batches(slot, p, e.lod_mesh[i], false);
        }
        first_behind_ = (uint32_t)batches_.size();
        if (view != ScatterView::Sun) return;
        for (size_t p = s.far_caster; p < (s.far_caster ? s.far_caster + 1 : s.near_parts); ++p) {
            const MeshEntry &e = r->meshes[mesh_of(p)];
            add_batches(slot, p, e.lod_count ? e.lod_mesh[e.lod_count - 1] : mesh_of(p), true);
        }
    }

    void take(uint32_t place) {
        const dai_scatter_place &p = scatter_.places[place];
        const float farther = view_ == ScatterView::Mirror ? MIRROR_COARSER : 1.0f;
        const float distance = rule_.distance(p.position) * farther * (1.0f - SPREAD * 0.5f + SPREAD * chance(p));
        const float gone = far_share(p, distance);
        count_.distant += gone >= 0.5f;
        ++count_.seen;
        const PatternShare all;
        if (gone > 0) take_far(place, p, all.below(gone));
        take_near(place, p, distance, all.above(gone));
    }

    void finish(ScatterPick *out, Count *count) {
        for (ScatterBatch &b : batches_) {
            if (b.places.empty() || r_->meshes[b.mesh].nothing_to_draw()) continue;
            out->instances += (uint32_t)b.places.size();
            out->batches.push_back(std::move(b));
        }
        count->seen += count_.seen;
        count->distant += count_.distant;
    }

private:
    // Copies that fade are a draw call of their own, right behind the others.
    void add_batches(uint32_t slot, size_t part, uint32_t mesh, bool behind) {
        for (const bool fading : { false, true }) batches_.push_back({ slot, (uint32_t)part, mesh, behind, fading, {}, {}, {} });
    }
    ScatterBatch *put(uint32_t first_batch, uint32_t level, uint32_t place, const PatternShare &share) {
        if (share.nothing()) return nullptr;
        const uint32_t pattern = share.flags();
        ScatterBatch &b = batches_[first_batch + 2 * level + (pattern != 0)];
        b.places.push_back(place);
        if (pattern) b.patterns.push_back(pattern);
        return &b;
    }
    void put_view(uint32_t place, uint32_t view, const PatternShare &share) {
        if (ScatterBatch *b = put(first_batch_[scatter_.far_part], 0, place, share)) b->views.push_back((uint8_t)view);
    }
    void take_far_picture(uint32_t place, const dai_scatter_place &p, const PatternShare &share) {
        const uint32_t views = scatter_.far_views;
        if (!views) {
            put(first_batch_[scatter_.far_part], 0, place, share);
            return;
        }
        const float round = 6.2831853f, at = (rule_.bearing(p.position) - p.yaw) / round * (float)views;
        const float first = floorf(at), next = (at - first - 0.5f) / VIEW_FADE + 0.5f;
        const uint32_t view = (uint32_t)((int64_t)first % views + views) % views;
        const float gone = fminf(fmaxf(next, 0.0f), 1.0f);
        put_view(place, view, share.above(gone));
        put_view(place, (view + 1) % views, share.below(gone));
        if (!scatter_.far_top) return;
        const float up = (rule_.rise(p.position) - TOP_FROM) / (TOP_FULL - TOP_FROM);
        put(first_batch_[scatter_.far_top], 0, place, share.below(fminf(fmaxf(up, 0.0f), 1.0f)));
    }
    void take_far(uint32_t place, const dai_scatter_place &p, const PatternShare &share) {
        if (view_ == ScatterView::Camera || view_ == ScatterView::Mirror) {
            take_far_picture(place, p, share);
        } else if (view_ == ScatterView::Sun) {
            for (uint32_t b = first_behind_; b < batches_.size(); b += 2) put(b, 0, place, share);
        } else {
            for (size_t part = 0; part < scatter_.near_parts; ++part)
                put(first_batch_[part], r_->meshes[mesh_of(part)].lod_count, place, share);
        }
    }
    void take_near(uint32_t place, const dai_scatter_place &p, float distance, const PatternShare &share) {
        if (share.nothing()) return;
        for (size_t part = 0; part < scatter_.near_parts; ++part) {
            const LodPick pick = rule_.pick(r_->meshes[mesh_of(part)], rule_.detail(radius_[part] * p.scale, distance));
            put(first_batch_[part], pick.level, place, share.above(pick.coarser));
            put(first_batch_[part], pick.level + 1, place, share.below(pick.coarser));
        }
    }
    uint32_t mesh_of(size_t part) const {
        const uint32_t mesh = scatter_.parts[part].mesh;
        return mesh < r_->meshes.size() ? mesh : (uint32_t)DAI_MESH_BOX;
    }
    float mesh_radius(size_t part) const {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = mesh_of(part);
        in.scale = scatter_.parts[part].scale;
        return vk_instance_radius(r_, in);
    }
    // How much the far part has taken over.
    float far_share(const dai_scatter_place &p, float distance) const {
        if (!scatter_.far_part) return 0;
        const float share = rule_.share(scatter_.radius * p.scale, distance);
        if (scatter_.far_distance <= 0) return rule_.past(FAR_SCREEN * rule_.bias, share);
        return rule_.past(rule_.share(scatter_.radius, scatter_.far_distance), share);
    }

    const dai_renderer *r_;
    const Scatter &scatter_;
    LodRule rule_;
    ScatterView view_;
    Count count_;
    std::vector<float> radius_;                 // of each part's mesh at scale 1
    std::vector<ScatterBatch> batches_;         // part by part, level by level, still and fading
    std::vector<uint32_t> first_batch_;         // of each part
    uint32_t first_behind_ = 0;                 // of the far casters, the last ones
};

ScatterPick pick(dai_renderer *r, ScatterView view, const ViewVolume &volume, const LodRule &rule, Count *count) {
    ScatterPick out;
    if (!r->scatters) return out;
    for (uint32_t slot = 0; slot < r->scatters->slots.size(); ++slot) {
        const Scatter &s = r->scatters->slots[slot];
        if (s.places.empty()) continue;
        Picker picker(r, s, slot, view, rule);
        for (const Cell &cell : s.cells) {
            if (!volume.holds(cell.middle, cell.radius)) continue;
            for (uint32_t i = cell.first; i < cell.first + cell.count; ++i) {
                const float radius = s.radius * reach_of(s.places[i]);
                if (rule.leaves_a_mark(radius) && volume.holds(s.places[i].position, radius)) picker.take(i);
            }
        }
        picker.finish(&out, count);
    }
    return out;
}

bool sound(const dai_scatter_desc *d) {
    if (!d || !d->places || !d->count || !d->parts || !d->part_count) return false;
    return std::all_of(d->places, d->places + d->count, [](const dai_scatter_place &p) {
        return std::isfinite(p.position.x) && std::isfinite(p.position.y) && std::isfinite(p.position.z) &&
               std::isfinite(p.yaw) && std::isfinite(p.scale) && std::isfinite(p.width) &&
               std::isfinite(p.lean_x) && std::isfinite(p.lean_z);
    });
}

} // namespace

ScatterPick vk_scatter_pick(dai_renderer *r, ScatterView view, const ViewVolume &volume, const LodRule &rule) {
    Count nobody_asks;
    return pick(r, view, volume, rule, &nobody_asks);
}

ScatterPick vk_scatter_pick_seen(dai_renderer *r, const ViewVolume &volume) {
    if (!r->scatters) return {};
    r->scatters->seen = Count();
    return pick(r, ScatterView::Camera, volume, LodRule(r), &r->scatters->seen);
}

void vk_scatter_append(dai_renderer *r, const ScatterPick &pick, std::vector<DrawRange> *ranges, uint32_t *written,
                       uint64_t *hash) {
    dai_render_instance *dst = (dai_render_instance *)r->frame->instances.mapped;
    const LodRule rule(r);
    for (const ScatterBatch &b : pick.batches) {
        const Scatter &s = r->scatters->slots[b.scatter];
        const dai_render_part &part = s.parts[b.part];
        const uint32_t material = part.material < r->materials.size() ? part.material : 0;
        ranges->push_back({ b.mesh, material, *written, (uint32_t)b.places.size(), b.fading });
        const dai_vec3 shift = b.behind ? s.shadow_shift(r->sun_dir) : dai_vec3{ 0, 0, 0 };
        for (size_t i = 0; i < b.places.size(); ++i) {
            dai_scatter_place place = s.places[b.places[i]];
            if (!b.views.empty()) place.yaw = rule.bearing(place.position);
            dai_render_instance in = instance_of(r, place, part, b.mesh);
            if (!b.views.empty()) in.uv_offset.x = (float)b.views[i] / (float)(s.far_views + 1);
            const float scale = place.scale * width_of(place);
            in.position = dai_vec3{ in.position.x + shift.x * scale, in.position.y + shift.y * scale, in.position.z + shift.z * scale };
            if (b.fading) in.flags |= b.patterns[i];
            dst[(*written)++] = in;
        }
        if (!hash) continue;
        *hash = vk_hash(&s.version, sizeof(s.version), *hash);
        *hash = vk_hash(&b.mesh, sizeof(b.mesh), *hash);
        *hash = vk_hash(b.places.data(), b.places.size() * sizeof(uint32_t), *hash);
        *hash = vk_hash(b.patterns.data(), b.patterns.size() * sizeof(uint32_t), *hash);
    }
}

void vk_scatter_destroy(dai_renderer *r) {
    delete r->scatters;
    r->scatters = nullptr;
}

extern "C" {

dai_scatter dai_render_scatter_create(dai_renderer *r, const dai_scatter_desc *desc) {
    if (!r) return 0;
    if (!sound(desc)) {
        std::snprintf(r->err, sizeof(r->err), "a scatter needs places and at least one part");
        return 0;
    }
    if (!r->scatters) r->scatters = new dai_scatters();
    std::vector<Scatter> &slots = r->scatters->slots;
    size_t slot = 0;
    while (slot < slots.size() && !slots[slot].places.empty()) ++slot;
    if (slot == slots.size()) slots.emplace_back();
    Scatter &s = slots[slot];
    s.places.assign(desc->places, desc->places + desc->count);
    s.parts.assign(desc->parts, desc->parts + desc->part_count);
    for (const dai_render_part &part : s.parts) {
        s.radius = fmaxf(s.radius, part_radius(r, part));
        s.wide = fmaxf(s.wide, part_width(r, part));
    }
    s.near_parts = s.parts.size();
    const auto add = [&](const dai_render_part *part) {
        if (part) s.parts.push_back(*part);
        return part ? s.parts.size() - 1 : 0;
    };
    s.far_part = add(desc->far_part);
    s.far_top = add(desc->far_top);
    s.far_caster = add(desc->far_caster);
    s.far_views = desc->far_part ? desc->far_views : 0;
    s.far_distance = desc->far_distance;
    s.version = ++r->scatters->versions;
    build_cells(&s);
    return (dai_scatter)slot + 1;
}

void dai_render_scatter_destroy(dai_renderer *r, dai_scatter scatter) {
    if (r && r->scatters && scatter && scatter <= r->scatters->slots.size()) r->scatters->slots[scatter - 1] = Scatter();
}

uint32_t dai_render_last_scattered(dai_renderer *r, uint32_t *far_ones) {
    if (far_ones) *far_ones = r && r->scatters ? r->scatters->seen.distant : 0;
    return r && r->scatters ? r->scatters->seen.seen : 0;
}

} // extern "C"

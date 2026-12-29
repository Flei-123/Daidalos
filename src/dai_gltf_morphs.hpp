// Morph targets of a glTF file: the shapes of a mesh and the clips that use them. A
// model counts its shapes once by name, however the targets of its meshes are ordered.
#ifndef DAI_GLTF_MORPHS_HPP
#define DAI_GLTF_MORPHS_HPP

#include "dai_gltf_common.hpp"
#include "dai_morph.h"

#include <algorithm>
#include <cmath>

namespace {

const float NO_MOVE = 1e-7f;        // metres

struct Shape {
    std::vector<uint32_t> vertices;
    std::vector<dai_vec3> moves, turns;
};

// Shapes of one clip over time, in the order of the model.
struct FaceTrack {
    std::vector<int>   shape;       // per target of the mesh
    bool               steps = false;
    std::vector<float> times, values;   // one value per target and time
};

inline int shape_named(std::vector<std::string> &names, const std::string &name) {
    const auto found = std::find(names.begin(), names.end(), name);
    if (found != names.end()) return (int)(found - names.begin());
    names.push_back(name);
    return (int)names.size() - 1;
}

// Which shape of the model each target of a mesh is.
inline std::vector<int> shapes_of_mesh(const Value *mesh, std::vector<std::string> &names) {
    std::vector<int> out;
    const Value *prims = mesh ? mesh->get("primitives") : nullptr;
    const Value *targets = prims && prims->size() ? prims->at(0)->get("targets") : nullptr;
    const Value *extras = mesh ? mesh->get("extras") : nullptr;
    const Value *said = extras ? extras->get("targetNames") : nullptr;
    for (size_t i = 0; targets && i < targets->size(); ++i) {
        const Value *name = said ? said->at(i) : nullptr;
        out.push_back(shape_named(names, name && name->type == Value::STRING ? name->string() : "shape" + std::to_string(i)));
    }
    return out;
}

inline bool read_shape(Loader &ld, const Value &target, size_t vertex_count, Shape *out) {
    std::vector<float> move, turn;
    if (target.int_at("POSITION", -1) >= 0 && !ld.read_accessor_float(target.int_at("POSITION", -1), 3, move, nullptr)) return false;
    if (target.int_at("NORMAL", -1) >= 0 && !ld.read_accessor_float(target.int_at("NORMAL", -1), 3, turn, nullptr)) return false;
    move.resize(vertex_count * 3, 0.0f);
    turn.resize(vertex_count * 3, 0.0f);
    for (size_t v = 0; v < vertex_count; ++v) {
        const float *m = &move[v * 3], *t = &turn[v * 3];
        if (std::fabs(m[0]) + std::fabs(m[1]) + std::fabs(m[2]) + std::fabs(t[0]) + std::fabs(t[1]) + std::fabs(t[2]) < NO_MOVE) continue;
        out->vertices.push_back((uint32_t)v);
        out->moves.push_back({ m[0], m[1], m[2] });
        out->turns.push_back({ t[0], t[1], t[2] });
    }
    return true;
}

// The targets of one primitive, put where the model counts them.
inline bool give_shapes(Loader &ld, dai_mesh mesh, uint32_t level, const Value &prim, size_t vertex_count, const std::vector<int> &places) {
    const Value *targets = prim.get("targets");
    if (!targets || !targets->size() || mesh < DAI_MESH_BUILTIN_COUNT) return true;
    std::vector<Shape> shapes(targets->size());
    std::vector<dai_morph> all;
    for (size_t i = 0; i < shapes.size() && i < places.size(); ++i) {
        if (!read_shape(ld, *targets->at(i), vertex_count, &shapes[i])) return false;
        const size_t place = (size_t)places[i];
        if (all.size() <= place) all.resize(place + 1, dai_morph{});
        all[place] = { shapes[i].vertices.data(), shapes[i].moves.data(), shapes[i].turns.data(), (uint32_t)shapes[i].vertices.size() };
    }
    if (dai_render_mesh_morphs(ld.r, mesh, level, all.data(), (uint32_t)all.size())) return true;
    return ld.fail("the shapes of mesh %d do not fit it", (int)mesh);
}

// The channel "weights" of a clip. false: unreadable, and left out like any such channel.
inline bool read_face_track(Loader &ld, const Value &sampler, const std::vector<int> &places, FaceTrack *out) {
    size_t keys = 0;
    std::vector<float> values;
    if (places.empty() || !ld.read_accessor_float(sampler.int_at("input", -1), 1, out->times, &keys) ||
        !ld.read_accessor_float(sampler.int_at("output", -1), 1, values, nullptr)) return false;
    const std::string way = sampler.str_at("interpolation", "LINEAR");
    const bool curves = way == "CUBICSPLINE";       // of which only the points are taken: weights are baked densely
    const size_t row = places.size(), rows_per_key = curves ? 3 : 1;
    if (!keys || values.size() < keys * row * rows_per_key) return false;
    for (size_t k = 0; k < keys; ++k) {
        const auto from = values.begin() + (std::ptrdiff_t)((k * rows_per_key + (curves ? 1 : 0)) * row);
        out->values.insert(out->values.end(), from, from + (std::ptrdiff_t)row);
    }
    out->shape = places;
    out->steps = way == "STEP";
    return true;
}

inline void sample_face(const FaceTrack &track, float time, float *weights, size_t count) {
    const size_t row = track.shape.size();
    const size_t after = (size_t)(std::upper_bound(track.times.begin(), track.times.end(), time) - track.times.begin());
    const size_t a = after ? after - 1 : 0, b = std::min(after, track.times.size() - 1);
    const float span = track.times[b] - track.times[a];
    const float share = track.steps || span <= 0 ? 0.0f : std::max(0.0f, (time - track.times[a]) / span);
    for (size_t i = 0; i < row; ++i)
        if ((size_t)track.shape[i] < count)
            weights[track.shape[i]] = track.values[a * row + i] * (1 - share) + track.values[b * row + i] * share;
}

} // namespace

#endif
